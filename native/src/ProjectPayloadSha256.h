#pragma once
#include <QCryptographicHash>
#ifdef GSW_E57_OPENSSL_SHA256
#include <memory>
#include <openssl/evp.h>
#endif

namespace gsw {
// Always SHA-256. Only an explicitly bound E57 working PLY may use EVP.
// Other archive entries and the default build keep Qt. One stream per
// reset, with no file or result cache. A failed stream has no valid digest.
class ProjectPayloadSha256 {
public:
  enum class Input { Other, StationPly };
  explicit ProjectPayloadSha256(Input input = Input::Other) { reset(input); }

  void reset(Input input) {
#ifdef GSW_E57_OPENSSL_SHA256
    if (input == Input::StationPly) {
      if (!ctx) ctx.reset(EVP_MD_CTX_new());
      const EVP_MD *md = EVP_sha256();
      valid = ctx && md && EVP_DigestInit_ex(ctx.get(), md, nullptr) == 1;
      return;
    }
    ctx.reset();
    valid = true;
#else
    Q_UNUSED(input);
#endif
    qt.reset();
  }

  // Also called from miniz C callbacks. Never retry with a partial stream.
  bool addData(QByteArrayView bytes) noexcept {
#ifdef GSW_E57_OPENSSL_SHA256
    if (!valid) return false;
    if (ctx) {
      valid = bytes.isEmpty() || EVP_DigestUpdate(ctx.get(), bytes.data(), size_t(bytes.size())) == 1;
      return valid;
    }
#endif
    qt.addData(bytes);
    return true;
  }

  QByteArray finishHex() {
#ifdef GSW_E57_OPENSSL_SHA256
    if (!valid) return {};
    if (ctx) {
      unsigned char bytes[EVP_MAX_MD_SIZE];
      unsigned int length = 0;
      valid = false;
      if (EVP_DigestFinal_ex(ctx.get(), bytes, &length) != 1 || length != 32) return {};
      return QByteArray(reinterpret_cast<const char *>(bytes), length).toHex();
    }
#endif
    return qt.result().toHex();
  }

private:
  QCryptographicHash qt{QCryptographicHash::Sha256};
#ifdef GSW_E57_OPENSSL_SHA256
  std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx{nullptr, EVP_MD_CTX_free};
  bool valid = true;
#endif
};
} // namespace gsw
