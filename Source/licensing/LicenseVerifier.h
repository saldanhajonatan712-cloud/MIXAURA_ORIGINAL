#pragma once
#include <juce_core/juce_core.h>

namespace mixaura::licensing
{
enum class Status { valid, missingPublicKey, malformed, invalidSignature, wrongProduct, expired, clockInvalid };
struct Result { Status status = Status::malformed; juce::String licenseId; juce::int64 expiresAt = 0; bool isValid() const noexcept { return status == Status::valid; } };

// RSA-PSS/SHA-256 verifier for the exact canonical token emitted by licensing/license_core.py.
// This implementation uses Windows CNG. Other platforms fail closed.
Result verify (const juce::String& token, juce::int64 nowUnixSeconds = -1);
const juce::String& publicKeyPem();
}
