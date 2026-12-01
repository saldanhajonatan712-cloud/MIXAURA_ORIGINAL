#include "LicenseStore.h"
#include "LicenseVerifier.h"

namespace mixaura::licensing
{
juce::File LicenseStore::file()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MIX AURA");
    dir.createDirectory();
    return dir.getChildFile ("license.token");
}

juce::String LicenseStore::load()
{
    auto f = file();
    if (! f.existsAsFile() || f.getSize() > 16384) return {};
    return f.loadFileAsString().trim();
}

bool LicenseStore::activate (const juce::String& token, juce::String& message)
{
    const auto result = verify (token);
    switch (result.status)
    {
        case Status::valid:
            if (! file().replaceWithText (token)) { message = "Não foi possível salvar a licença."; return false; }
            message = "Licença ativada. ID: " + result.licenseId;
            return true;
        case Status::missingPublicKey: message = "Verificação ainda não configurada: falta incorporar a chave pública de produção."; break;
        case Status::expired: message = "Licença expirada."; break;
        case Status::wrongProduct: message = "Licença incompatível com o MIX AURA."; break;
        case Status::clockInvalid: message = "Data/hora inválida para validar a licença."; break;
        case Status::invalidSignature: message = "Assinatura da licença inválida."; break;
        default: message = "Formato de licença inválido."; break;
    }
    return false;
}
}
