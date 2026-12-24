// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file plugin_signature.cpp
/// @brief Implementation of plugin signature verification

#include <kalahari/core/plugin_signature.h>

#include <kalahari/core/logger.h>
#include <kalahari/core/trusted_keys.h>
#include <kalahari/core/unicode_paths.h>
#include <kalahari/core/zip_handles.h>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <openssl/evp.h>
#include <openssl/types.h>
#include <zip.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::core {

namespace {

/// A file of a plugin archive: its name and the SHA-256 of its content
struct FileEntry {
    std::string name;                  ///< The name in the archive
    std::vector<uint8_t> contentHash;  ///< The SHA-256 of the content
};

/// A digest of OpenSSL, freed when it goes
using DigestContext = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;

/// A new SHA-256 digest, or none when OpenSSL cannot start one
DigestContext newSha256() {
    DigestContext digest(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
    if (digest && EVP_DigestInit_ex(digest.get(), EVP_sha256(), nullptr) != 1) {
        digest.reset();
    }
    return digest;
}

/// The bytes of SHA-256 digest @p digest, which ends
std::vector<uint8_t> finish(EVP_MD_CTX* digest) {
    std::vector<uint8_t> hash(EVP_MD_size(EVP_sha256()));
    unsigned int length = 0;
    EVP_DigestFinal_ex(digest, hash.data(), &length);
    hash.resize(length);
    return hash;
}

/// The SHA-256 of the content of entry @p index, @p name, of @p archive; nullopt when it
/// cannot be read
std::optional<std::vector<uint8_t>> entryHash(zip_t* archive, zip_int64_t index,
                                              const std::string& name) {
    const ZipFile file(zip_fopen_index(archive, index, 0));
    if (!file) {
        Logger::getInstance().warn("PluginSignature: Failed to open entry: {}", name);
        return std::nullopt;
    }
    const DigestContext digest = newSha256();
    if (!digest) {
        return std::nullopt;
    }
    std::array<char, ZIP_READ_CHUNK> buffer{};
    zip_int64_t bytesRead = 0;
    while ((bytesRead = zip_fread(file.get(), buffer.data(), buffer.size())) > 0) {
        EVP_DigestUpdate(digest.get(), buffer.data(), static_cast<size_t>(bytesRead));
    }
    return finish(digest.get());
}

}  // namespace

// ============================================================================
// Public API
// ============================================================================

std::string PluginSignature::resultToString(VerifyResult result) {
    switch (result) {
        case VerifyResult::Valid:
            return "Valid";
        case VerifyResult::Invalid:
            return "Invalid";
        case VerifyResult::NotFound:
            return "NotFound";
        case VerifyResult::KeyNotTrusted:
            return "KeyNotTrusted";
        case VerifyResult::FormatError:
            return "FormatError";
        default:
            return "Unknown";
    }
}

PluginSignature::VerifyResult PluginSignature::verify(
    const std::filesystem::path& kpluginPath,
    std::string& signedBy,
    std::string& errorMessage
) {
    signedBy.clear();
    errorMessage.clear();

    // Check if plugin file exists
    if (!std::filesystem::exists(kpluginPath)) {
        errorMessage = "Plugin file does not exist: " + pathText(kpluginPath);
        Logger::getInstance().error("PluginSignature: {}", errorMessage);
        return VerifyResult::FormatError;
    }

    // Check for signature file
    std::filesystem::path sigPath = kpluginPath;
    sigPath += ".sig";

    if (!std::filesystem::exists(sigPath)) {
        errorMessage = "Signature file not found: " + pathText(sigPath);
        Logger::getInstance().debug("PluginSignature: {}", errorMessage);
        return VerifyResult::NotFound;
    }

    // Parse signature file
    std::string algorithm;
    std::string expectedHash;
    std::vector<uint8_t> signature;
    std::string publisherId;

    if (!parseSignatureFile(sigPath, algorithm, expectedHash, signature, publisherId)) {
        errorMessage = "Failed to parse signature file";
        Logger::getInstance().error("PluginSignature: {}", errorMessage);
        return VerifyResult::FormatError;
    }

    // Verify algorithm
    if (algorithm != "ed25519") {
        errorMessage = "Unsupported signature algorithm: " + algorithm;
        Logger::getInstance().error("PluginSignature: {}", errorMessage);
        return VerifyResult::FormatError;
    }

    // Check if publisher is trusted
    auto& trustedKeys = TrustedKeys::getInstance();
    if (!trustedKeys.isTrusted(publisherId)) {
        errorMessage = "Publisher not trusted: " + publisherId;
        Logger::getInstance().warn("PluginSignature: {}", errorMessage);
        return VerifyResult::KeyNotTrusted;
    }

    // Get publisher's public key
    auto publicKeyOpt = trustedKeys.getPublicKey(publisherId);
    if (!publicKeyOpt.has_value()) {
        errorMessage = "Failed to retrieve public key for: " + publisherId;
        Logger::getInstance().error("PluginSignature: {}", errorMessage);
        return VerifyResult::KeyNotTrusted;
    }

    const std::vector<uint8_t>& publicKey = publicKeyOpt.value();

    // Compute archive hash
    const std::string actualHash = computeArchiveHash(kpluginPath);
    if (actualHash.empty()) {
        errorMessage = "Failed to compute archive hash";
        Logger::getInstance().error("PluginSignature: {}", errorMessage);
        return VerifyResult::FormatError;
    }

    // Verify hash matches
    if (actualHash != expectedHash) {
        errorMessage = "Archive hash mismatch. Expected: " + expectedHash +
                       ", Actual: " + actualHash;
        Logger::getInstance().error("PluginSignature: {}", errorMessage);
        return VerifyResult::Invalid;
    }

    // Prepare message for verification (the hash bytes)
    const std::vector<uint8_t> messageBytes(actualHash.begin(), actualHash.end());

    // Verify Ed25519 signature
    if (!verifyEd25519(publicKey, messageBytes, signature)) {
        errorMessage = "Signature verification failed";
        Logger::getInstance().error("PluginSignature: {}", errorMessage);
        return VerifyResult::Invalid;
    }

    // Success
    signedBy = publisherId;
    Logger::getInstance().info("PluginSignature: Verified {} signed by {}",
                               pathText(kpluginPath.filename()), publisherId);
    return VerifyResult::Valid;
}

std::string PluginSignature::computeArchiveHash(
    const std::filesystem::path& kpluginPath
) {
    int zipError = 0;
    const ZipArchive archive(openZipFile(kpluginPath, ZIP_RDONLY, &zipError));

    if (!archive) {
        zip_error_t error;
        zip_error_init_with_code(&error, zipError);
        Logger::getInstance().error("PluginSignature: Failed to open archive {}: {}",
                                    pathText(kpluginPath.filename()),
                                    zip_error_strerror(&error));
        zip_error_fini(&error);
        return "";
    }

    // Get number of entries
    const zip_int64_t numEntries = zip_get_num_entries(archive.get(), 0);
    if (numEntries < 0) {
        Logger::getInstance().error("PluginSignature: Failed to get entry count");
        return "";
    }

    // Collect file names and content hashes; the folders (ending with /) and the files that
    // cannot be read are left out
    std::vector<FileEntry> entries;
    for (zip_int64_t i = 0; i < numEntries; ++i) {
        const char* entryName = zip_get_name(archive.get(), i, 0);
        if (entryName == nullptr) {
            continue;
        }
        std::string name(entryName);
        if (!name.empty() && name.back() == '/') {
            continue;
        }
        if (std::optional<std::vector<uint8_t>> hash = entryHash(archive.get(), i, name)) {
            entries.push_back({.name = std::move(name), .contentHash = std::move(*hash)});
        }
    }

    // Sort entries by name (deterministic order)
    std::ranges::sort(entries,
                      [](const FileEntry& a, const FileEntry& b) { return a.name < b.name; });

    // Compute final hash: SHA256(name1 || hash1 || name2 || hash2 || ...)
    const DigestContext digest = newSha256();
    if (!digest) {
        return "";
    }
    for (const auto& entry : entries) {
        EVP_DigestUpdate(digest.get(), entry.name.data(), entry.name.size());
        EVP_DigestUpdate(digest.get(), entry.contentHash.data(), entry.contentHash.size());
    }
    return bytesToHex(finish(digest.get()));
}

// ============================================================================
// Private Implementation
// ============================================================================

bool PluginSignature::verifyEd25519(
    const std::vector<uint8_t>& publicKey,
    const std::vector<uint8_t>& message,
    const std::vector<uint8_t>& signature
) {
    if (publicKey.size() != PUBLIC_KEY_SIZE) {
        Logger::getInstance().error("PluginSignature: Invalid public key size: {}",
                                    publicKey.size());
        return false;
    }

    if (signature.size() != SIGNATURE_SIZE) {
        Logger::getInstance().error("PluginSignature: Invalid signature size: {}",
                                    signature.size());
        return false;
    }

    // Create EVP_PKEY from raw public key
    EVP_PKEY* pkey = EVP_PKEY_new_raw_public_key(
        EVP_PKEY_ED25519,
        nullptr,
        publicKey.data(),
        publicKey.size()
    );

    if (pkey == nullptr) {
        Logger::getInstance().error("PluginSignature: Failed to create EVP_PKEY");
        return false;
    }

    // Create verification context
    EVP_MD_CTX* mdCtx = EVP_MD_CTX_new();
    if (mdCtx == nullptr) {
        EVP_PKEY_free(pkey);
        Logger::getInstance().error("PluginSignature: Failed to create EVP_MD_CTX");
        return false;
    }

    // Initialize verification (Ed25519 uses DigestVerifyInit with NULL digest)
    if (EVP_DigestVerifyInit(mdCtx, nullptr, nullptr, nullptr, pkey) != 1) {
        EVP_MD_CTX_free(mdCtx);
        EVP_PKEY_free(pkey);
        Logger::getInstance().error("PluginSignature: EVP_DigestVerifyInit failed");
        return false;
    }

    // Verify signature (Ed25519 does signing and verification in one step)
    const int result = EVP_DigestVerify(
        mdCtx,
        signature.data(),
        signature.size(),
        message.data(),
        message.size()
    );

    EVP_MD_CTX_free(mdCtx);
    EVP_PKEY_free(pkey);

    return result == 1;
}

bool PluginSignature::parseSignatureFile(
    const std::filesystem::path& sigPath,
    std::string& algorithm,
    std::string& archiveHash,
    std::vector<uint8_t>& signature,
    std::string& signedBy
) {
    try {
        // Read signature file
        std::ifstream file(sigPath);
        if (!file) {
            Logger::getInstance().error("PluginSignature: Cannot open signature file: {}",
                                        pathText(sigPath));
            return false;
        }

        nlohmann::json sigJson;
        file >> sigJson;

        // Validate version
        int version = sigJson.value("version", 0);
        if (version != 1) {
            Logger::getInstance().error("PluginSignature: Unsupported signature version: {}",
                                        version);
            return false;
        }

        // Extract fields
        algorithm = sigJson.at("algorithm").get<std::string>();
        archiveHash = sigJson.at("archive_hash").get<std::string>();
        signedBy = sigJson.at("signed_by").get<std::string>();

        // Decode base64 signature
        const std::string signatureBase64 = sigJson.at("signature").get<std::string>();
        signature = base64Decode(signatureBase64);

        if (signature.empty()) {
            Logger::getInstance().error("PluginSignature: Failed to decode signature");
            return false;
        }

        return true;
    }
    catch (const nlohmann::json::exception& e) {
        Logger::getInstance().error("PluginSignature: JSON parsing error: {}", e.what());
        return false;
    }
    catch (const std::exception& e) {
        Logger::getInstance().error("PluginSignature: Error parsing signature: {}", e.what());
        return false;
    }
}

std::vector<uint8_t> PluginSignature::base64Decode(const std::string& base64) {
    // Calculate decoded length
    const size_t inputLen = base64.size();
    if (inputLen == 0) {
        return {};
    }

    // Count padding
    size_t padding = 0;
    if (inputLen >= 1 && base64[inputLen - 1] == '=') {
        padding++;
    }
    if (inputLen >= 2 && base64[inputLen - 2] == '=') {
        padding++;
    }

    // Calculate output length
    const size_t outputLen = ((inputLen / 4) * 3) - padding;

    std::vector<uint8_t> decoded(outputLen);

    // Use OpenSSL's EVP_DecodeBlock
    EVP_ENCODE_CTX* ctx = EVP_ENCODE_CTX_new();
    if (ctx == nullptr) {
        return {};
    }

    EVP_DecodeInit(ctx);

    int outLen = 0;
    int tmpLen = 0;

    if (EVP_DecodeUpdate(ctx,
                         decoded.data(),
                         &outLen,
                         reinterpret_cast<const unsigned char*>(base64.data()),
                         static_cast<int>(inputLen)) < 0) {
        EVP_ENCODE_CTX_free(ctx);
        return {};
    }

    // The end goes after what EVP_DecodeUpdate() wrote
    if (EVP_DecodeFinal(ctx, std::span(decoded).subspan(static_cast<size_t>(outLen)).data(),
                        &tmpLen) < 0) {
        EVP_ENCODE_CTX_free(ctx);
        return {};
    }

    outLen += tmpLen;
    EVP_ENCODE_CTX_free(ctx);

    decoded.resize(static_cast<size_t>(outLen));
    return decoded;
}

std::string PluginSignature::base64Encode(const std::vector<uint8_t>& data) {
    if (data.empty()) {
        return "";
    }

    // Calculate output length (4 bytes for every 3 input bytes, rounded up)
    const size_t outputLen = (((data.size() + 2) / 3) * 4) + 1;  // +1 for null terminator

    std::vector<unsigned char> encoded(outputLen);

    EVP_ENCODE_CTX* ctx = EVP_ENCODE_CTX_new();
    if (ctx == nullptr) {
        return "";
    }

    EVP_EncodeInit(ctx);

    int outLen = 0;
    EVP_EncodeUpdate(ctx,
                     encoded.data(),
                     &outLen,
                     data.data(),
                     static_cast<int>(data.size()));

    int finalLen = 0;
    EVP_EncodeFinal(ctx, encoded.data() + outLen, &finalLen);

    EVP_ENCODE_CTX_free(ctx);

    // Remove any trailing newlines added by OpenSSL
    std::string result(encoded.begin(), encoded.begin() + outLen + finalLen);
    while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) {
        result.pop_back();
    }

    return result;
}

std::string PluginSignature::bytesToHex(const std::vector<uint8_t>& data) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (const uint8_t byte : data) {
        oss << std::setw(2) << static_cast<int>(byte);
    }
    return oss.str();
}

} // namespace kalahari::core
