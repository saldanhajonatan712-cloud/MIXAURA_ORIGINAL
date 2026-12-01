#include "LicenseVerifier.h"
#include "LicensePublicKey.h"
#include <juce_core/juce_core.h>

#if JUCE_WINDOWS
 #include <windows.h>
 #include <bcrypt.h>
 #pragma comment(lib, "bcrypt.lib")
#endif

namespace mixaura::licensing
{
namespace
{
constexpr size_t maxToken = 16384;
constexpr size_t maxPayload = 8192;

bool b64url (const juce::String& input, juce::MemoryBlock& output)
{
    if (input.isEmpty() || input.containsWhitespace()) return false;
    auto s = input.replaceCharacter ('-', '+').replaceCharacter ('_', '/');
    while ((s.length() % 4) != 0) s += "=";
    juce::MemoryOutputStream stream (output, false);
    if (! juce::Base64::convertFromBase64 (stream, s)) return false;
    return output.getSize() > 0;
}

bool derLength (const uint8_t*& p, const uint8_t* end, size_t& n)
{
    if (p >= end) return false;
    const uint8_t first = *p++;
    if ((first & 0x80) == 0) { n = first; return n <= (size_t) (end - p); }
    const unsigned count = first & 0x7f;
    if (count == 0 || count > sizeof (size_t) || (size_t) (end - p) < count) return false;
    n = 0;
    for (unsigned i = 0; i < count; ++i) { if (n > (SIZE_MAX >> 8)) return false; n = (n << 8) | *p++; }
    return n <= (size_t) (end - p);
}

bool derItem (const uint8_t*& p, const uint8_t* end, uint8_t tag, const uint8_t*& value, size_t& length)
{
    if (p >= end || *p++ != tag || ! derLength (p, end, length)) return false;
    value = p; p += length; return true;
}

bool rsaBlobFromPem (juce::MemoryBlock& blob)
{
    auto pem = publicKeyPem();
    if (pem.isEmpty() || ! pem.contains ("BEGIN PUBLIC KEY")) return false;
    auto body = pem.fromFirstOccurrenceOf ("-----BEGIN PUBLIC KEY-----", false, false)
                    .upToFirstOccurrenceOf ("-----END PUBLIC KEY-----", false, false).removeCharacters ("\r\n \t");
    juce::MemoryBlock der;
    if (! b64url (body.replaceCharacter ('+', '-').replaceCharacter ('/', '_'), der)) return false;
    // DER SubjectPublicKeyInfo ::= SEQUENCE { algorithm, BIT STRING(RSAPublicKey) }
    auto* p = static_cast<const uint8_t*> (der.getData()); const auto* end = p + der.getSize();
    const uint8_t *outer = nullptr, *algorithm = nullptr, *bits = nullptr; size_t outerLen = 0, algLen = 0, bitsLen = 0;
    if (! derItem (p, end, 0x30, outer, outerLen) || p != end) return false;
    p = outer; end = outer + outerLen;
    if (! derItem (p, end, 0x30, algorithm, algLen) || ! derItem (p, end, 0x03, bits, bitsLen) || p != end || bitsLen < 2 || bits[0] != 0) return false;
    p = bits + 1; end = bits + bitsLen;
    const uint8_t *seq = nullptr; size_t seqLen = 0;
    if (! derItem (p, end, 0x30, seq, seqLen) || p != end) return false;
    p = seq; end = seq + seqLen;
    const uint8_t *mod = nullptr, *exp = nullptr; size_t modLen = 0, expLen = 0;
    if (! derItem (p, end, 0x02, mod, modLen) || ! derItem (p, end, 0x02, exp, expLen) || p != end) return false;
    while (modLen > 1 && *mod == 0) { ++mod; --modLen; }
    while (expLen > 1 && *exp == 0) { ++exp; --expLen; }
    if (modLen < 384 || modLen > 512 || expLen == 0 || expLen > 8) return false;
    BCRYPT_RSAKEY_BLOB header { BCRYPT_RSAPUBLIC_MAGIC, (ULONG) (modLen * 8), (ULONG) expLen, (ULONG) modLen, 0, 0 };
    blob.setSize (sizeof (header) + expLen + modLen, true);
    auto* out = static_cast<uint8_t*> (blob.getData());
    std::memcpy (out, &header, sizeof header); std::memcpy (out + sizeof header, exp, expLen);
    std::memcpy (out + sizeof header + expLen, mod, modLen);
    return true;
}

bool allowedId (const juce::String& value, int maxLength)
{
    if (value.isEmpty() || value.length() > maxLength) return false;
    for (auto c : value) if (! ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) return false;
    return true;
}

juce::String expectedPayload (const juce::String& id, juce::int64 issued, juce::int64 expires, const juce::String& machine)
{
    // Python canonical_json sorts keys and emits these scalar values without whitespace.
    return "{\"expires_at\":" + juce::String (expires) + ",\"issued_at\":" + juce::String (issued)
         + ",\"license_id\":\"" + id + "\",\"machine_id\":"
         + (machine.isEmpty() ? "null" : "\"" + machine + "\"")
         + ",\"product\":\"com.mixaura.dragon\",\"v\":1}";
}
}

const juce::String& publicKeyPem() { return mixaura::licensing::embeddedPublicKey; }

Result verify (const juce::String& token, juce::int64 now)
{
    Result result;
    if (publicKeyPem().isEmpty()) { result.status = Status::missingPublicKey; return result; }
    if (token.isEmpty() || token.length() > (int) maxToken || token.getNumOccurrencesOf (".") != 1) return result;
#if JUCE_WINDOWS
    auto payloadText = token.upToFirstOccurrenceOf (".", false, false);
    auto signatureText = token.fromFirstOccurrenceOf (".", false, false);
    juce::MemoryBlock payload, signature, keyBlob;
    if (! b64url (payloadText, payload) || ! b64url (signatureText, signature) || payload.getSize() > maxPayload || ! rsaBlobFromPem (keyBlob)) return result;
    juce::String payloadString (static_cast<const char*> (payload.getData()), (int) payload.getSize());
    auto parsed = juce::JSON::parse (payloadString);
    if (! parsed.isObject()) return result;
    auto obj = parsed.getDynamicObject();
    const auto version = obj->getProperty ("v");
    const auto product = obj->getProperty ("product").toString();
    const auto id = obj->getProperty ("license_id").toString();
    const auto machineVar = obj->getProperty ("machine_id");
    const auto machine = machineVar.isVoid() || machineVar.isObject() == false && machineVar.toString() == "null" ? juce::String() : machineVar.toString();
    if (! version.isInt() || (int) version != 1 || product != "com.mixaura.dragon" || ! allowedId (id, 80)
        || (! machine.isEmpty() && ! allowedId (machine, 128))) { result.status = Status::wrongProduct; return result; }
    const auto issued = (juce::int64) obj->getProperty ("issued_at");
    const auto expires = (juce::int64) obj->getProperty ("expires_at");
    if (issued < 0 || expires <= issued || payloadString != expectedPayload (id, issued, expires, machine)) return result;
    if (now < 0) now = (juce::int64) juce::Time::getCurrentTime().toMilliseconds() / 1000;
    if (issued > now + 300) { result.status = Status::clockInvalid; return result; }
    if (now >= expires) { result.status = Status::expired; return result; }

    BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_KEY_HANDLE pub = nullptr; bool ok = false;
    if (BCryptOpenAlgorithmProvider (&alg, BCRYPT_RSA_ALGORITHM, nullptr, 0) >= 0
        && BCryptImportKeyPair (alg, nullptr, BCRYPT_RSAPUBLIC_BLOB, &pub,
             static_cast<PUCHAR> (keyBlob.getData()), (ULONG) keyBlob.getSize(), 0) >= 0)
    {
        BCRYPT_PSS_PADDING_INFO pss { BCRYPT_SHA256_ALGORITHM, 32 };
        ok = BCryptVerifySignature (pub, &pss, static_cast<PUCHAR> (payload.getData()), (ULONG) payload.getSize(),
                                   static_cast<PUCHAR> (signature.getData()), (ULONG) signature.getSize(),
                                   BCRYPT_PAD_PSS) >= 0;
    }
    if (pub) BCryptDestroyKey (pub);
    if (alg) BCryptCloseAlgorithmProvider (alg, 0);
    if (! ok) { result.status = Status::invalidSignature; return result; }
    result.status = Status::valid; result.licenseId = id; result.expiresAt = expires;
    return result;
#else
    juce::ignoreUnused (now);
    result.status = Status::invalidSignature; // Fail closed on platforms without the vetted verifier.
    return result;
#endif
}
}
