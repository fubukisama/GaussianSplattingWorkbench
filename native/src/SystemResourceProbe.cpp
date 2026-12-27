#include "SystemResourceProbe.h"

#include <QByteArray>
#include <QOpenGLContext>
#include <QOpenGLFunctions>

#ifdef Q_OS_LINUX
#include "LinuxMemoryProbe.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#endif

#include <array>
#include <bit>
#include <cstring>
#include <limits>
#include <memory>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_4.h>
#endif

namespace gsw {
#ifdef Q_OS_LINUX
namespace {
QByteArray kernelFile(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  const QByteArray bytes = file.readAll();
  return file.error() == QFileDevice::NoError ? bytes : QByteArray{};
}

qint64 nonnegativeNumber(const QByteArray &value) {
  bool ok = false;
  const qint64 number = value.toLongLong(&ok);
  return ok && number >= 0 ? number : -1;
}

qint64 meminfoBytes(const QList<QByteArray> &lines, const QByteArray &key) {
  for (const auto &line : lines) {
    if (!line.startsWith(key)) continue;
    const auto words = line.simplified().split(' ');
    if (words.size() != 3 || words[0] != key || words[2] != "kB") return -1;
    const auto kib = nonnegativeNumber(words[1]);
    if (kib < 0 || kib > std::numeric_limits<qint64>::max() / 1024) return -1;
    return kib * 1024;
  }
  return -1;
}

QString mountPath(QByteArray field) {
  // mountinfo escapes these characters, including literal backslashes.
  return QFile::decodeName(field.replace("\\040", " ").replace("\\011", "\t")
                               .replace("\\012", "\n").replace("\\134", "\\"));
}

bool applyMemoryLimits(const QByteArray &membership, const QByteArray &mountinfo,
                       qint64 &available) {
  QString group;
  bool unified = true;
  for (const auto &line : membership.split('\n')) {
    const auto first = line.indexOf(':');
    const auto separator = line.indexOf(':', first + 1);
    if (separator < 0) continue;
    const bool legacy = line.mid(first + 1, separator - first - 1)
                            .split(',').contains("memory");
    if (!legacy && !line.startsWith("0::")) continue;
    group = QFile::decodeName(line.mid(separator + 1));
    if (legacy) { // A hybrid hierarchy can have v1 memory and a v2 entry.
      unified = false;
      break;
    }
  }
  if (group.isEmpty()) return true;
  if (!group.startsWith('/') || QDir::cleanPath(group) != group) return false;
  const auto type = unified ? "cgroup2" : "cgroup";
  const auto limitFile = unified ? "/memory.max" : "/memory.limit_in_bytes";
  const auto usageFile = unified ? "/memory.current" : "/memory.usage_in_bytes";
  QString mount;
  QString path;
  qsizetype shortestRoot = std::numeric_limits<qsizetype>::max();
  for (const auto &line : mountinfo.split('\n')) {
    const auto fields = line.split(' ');
    const auto sep = fields.indexOf("-", 6);
    if (sep < 6 || fields.size() <= sep + 3 || fields[sep + 1] != type ||
        (!unified && !fields[sep + 3].split(',').contains("memory")))
      continue;
    const QString root = mountPath(fields[3]);
    const QString target = mountPath(fields[4]);
    if (!target.startsWith('/') || QDir::cleanPath(target) != target ||
        !root.startsWith('/') || root.size() >= shortestRoot) continue;
    // A bind mount can hide a stricter parent. Prefer the matching mount
    // exposing the most ancestors, independent of the mount table order.
    QString relative = group;
    if (root != "/" && group != "/") {
      if (group != root && !group.startsWith(root + '/')) continue;
      relative = group.mid(root.size());
    }
    const QString candidate = QDir::cleanPath(target + relative);
    if (!QFileInfo(candidate).isDir()) continue;
    mount = target;
    path = candidate;
    shortestRoot = root.size();
    if (root == "/") break;
  }
  // A root-only namespace can expose procfs without a cgroup filesystem.
  // Never use host headroom for a known non-root group we cannot resolve.
  if (mount.isEmpty()) return group == "/";
  // Charges at an ancestor also include siblings. Take the minimum across
  // all visible levels. An unlimited leaf may have a constrained parent.
  for (;;) {
    const QString limitPath = path + limitFile;
    if (QFileInfo::exists(limitPath)) {
      const auto raw = kernelFile(limitPath).trimmed();
      if (!(unified && raw == "max")) {
        const auto limit = nonnegativeNumber(raw);
        const auto usage = nonnegativeNumber(kernelFile(path + usageFile));
        if (limit < 0 || usage < 0) return false;
        available = std::min(available, std::max<qint64>(0, limit - usage));
      }
    }
    if (path == mount) return true;
    path = QFileInfo(path).path();
  }
}
} // namespace

SystemResourceSnapshot detail::linuxMemory(
    const QByteArray &meminfo, const QByteArray &overcommitMode,
    const QByteArray &membership, const QByteArray &mountinfo) {
  const auto lines = meminfo.split('\n');
  const auto total = meminfoBytes(lines, "MemTotal:");
  auto available = meminfoBytes(lines, "MemAvailable:");
  const auto mode = nonnegativeNumber(overcommitMode);
  if (total <= 0 || available < 0 || available > total || mode < 0 || mode > 2 ||
      !applyMemoryLimits(membership, mountinfo, available)) return {};

  // Only strict overcommit enforces CommitLimit. In modes 0/1 the ledger
  // uses available RAM as its bound, without crediting swap or reporting a
  // separate process commit allowance in the dialog.
  qint64 headroom = available;
  if (mode == 2) {
    const auto limit = meminfoBytes(lines, "CommitLimit:");
    const auto used = meminfoBytes(lines, "Committed_AS:");
    if (limit < 0 || used < 0) return {};
    headroom = std::min(available, std::max<qint64>(0, limit - used));
  }
  SystemResourceSnapshot result;
  result.physicalTotalBytes = total;
  result.physicalAvailableBytes = available;
  result.commitAvailableBytes = headroom;
  result.systemMemoryKnown = true;
  return result;
}
#endif

namespace {

#ifdef Q_OS_WIN
qint64 boundedBytes(const quint64 bytes) {
  constexpr auto maximum =
      static_cast<quint64>(std::numeric_limits<qint64>::max());
  return static_cast<qint64>(bytes > maximum ? maximum : bytes);
}
#endif

void probeSystemMemory(SystemResourceSnapshot &snapshot) {
#ifdef Q_OS_WIN
  MEMORYSTATUSEX memory{};
  memory.dwLength = static_cast<DWORD>(sizeof(memory));
  if (GlobalMemoryStatusEx(&memory) != FALSE) {
    snapshot.physicalTotalBytes = boundedBytes(memory.ullTotalPhys);
    snapshot.physicalAvailableBytes = boundedBytes(memory.ullAvailPhys);
    // Despite its name, ullAvailPageFile is the current process's remaining
    // commit allowance, not the size or free space of a disk paging file.
    snapshot.commitAvailableBytes = boundedBytes(memory.ullAvailPageFile);
    snapshot.systemMemoryKnown = true;
  }
#elif defined(Q_OS_LINUX)
  snapshot = detail::linuxMemory(
      kernelFile(QStringLiteral("/proc/meminfo")),
      kernelFile(QStringLiteral("/proc/sys/vm/overcommit_memory")),
      kernelFile(QStringLiteral("/proc/self/cgroup")),
      kernelFile(QStringLiteral("/proc/self/mountinfo")));
#else
  Q_UNUSED(snapshot);
#endif
}

#ifdef Q_OS_WIN
class DxgiModule final {
public:
  DxgiModule()
      : mHandle(LoadLibraryExW(L"dxgi.dll", nullptr,
                              LOAD_LIBRARY_SEARCH_SYSTEM32)) {}
  ~DxgiModule() {
    if (mHandle != nullptr) {
      FreeLibrary(mHandle);
    }
  }
  DxgiModule(const DxgiModule &) = delete;
  DxgiModule &operator=(const DxgiModule &) = delete;

  [[nodiscard]] HMODULE handle() const { return mHandle; }

private:
  HMODULE mHandle = nullptr;
};

template <typename T> struct ReleaseComObject final {
  void operator()(T *object) const noexcept {
    if (object != nullptr) {
      object->Release();
    }
  }
};

template <typename T>
using ComObject = std::unique_ptr<T, ReleaseComObject<T>>;

bool probeDxgi(QOpenGLContext *context, QOpenGLFunctions *functions,
               SystemResourceSnapshot &snapshot) {
  const bool exposesDeviceLuid =
      context->hasExtension(QByteArrayLiteral("GL_EXT_memory_object_win32")) ||
      context->hasExtension(QByteArrayLiteral("GL_EXT_semaphore_win32"));
  if (!exposesDeviceLuid) {
    return false;
  }
  using GetUnsignedBytevProc = void(QOPENGLF_APIENTRYP)(GLenum, GLubyte *);
  const auto getUnsignedBytev = reinterpret_cast<GetUnsignedBytevProc>(
      context->getProcAddress("glGetUnsignedBytevEXT"));
  if (getUnsignedBytev == nullptr) {
    return false;
  }

  constexpr GLenum kDeviceLuidExt = 0x9599;
  constexpr GLenum kDeviceNodeMaskExt = 0x959A;
  std::array<GLubyte, 8> luidBytes{};
  getUnsignedBytev(kDeviceLuidExt, luidBytes.data());
  GLint signedNodeMask = 0;
  functions->glGetIntegerv(kDeviceNodeMaskExt, &signedNodeMask);
  const auto nodeMask = static_cast<quint32>(signedNodeMask);
  snapshot.nodeMask = nodeMask;
  // Multiple device nodes have separate budgets. Do not attribute a single
  // node's headroom to an entire linked-device OpenGL context.
  if (!std::has_single_bit(nodeMask)) {
    return false;
  }
  LUID luid{};
  static_assert(sizeof(luid) == luidBytes.size());
  std::memcpy(&luid, luidBytes.data(), sizeof(luid));

  // Resolve only the Windows system DLL. No adapter is enumerated or chosen by
  // vendor/name/maximum VRAM when the OpenGL device identity is unavailable.
  const DxgiModule module;
  if (module.handle() == nullptr) {
    return false;
  }
  using CreateFactoryProc = HRESULT(WINAPI *)(REFIID, void **);
  const auto createFactory = reinterpret_cast<CreateFactoryProc>(
      GetProcAddress(module.handle(), "CreateDXGIFactory1"));
  if (createFactory == nullptr) {
    return false;
  }

  IDXGIFactory4 *rawFactory = nullptr;
  const HRESULT factoryResult = createFactory(
      __uuidof(IDXGIFactory4), reinterpret_cast<void **>(&rawFactory));
  const ComObject<IDXGIFactory4> factory(rawFactory);
  if (FAILED(factoryResult) || factory == nullptr) {
    return false;
  }
  IDXGIAdapter3 *rawAdapter = nullptr;
  const HRESULT adapterResult = factory->EnumAdapterByLuid(
      luid, __uuidof(IDXGIAdapter3), reinterpret_cast<void **>(&rawAdapter));
  const ComObject<IDXGIAdapter3> adapter(rawAdapter);
  if (FAILED(adapterResult) || adapter == nullptr) {
    return false;
  }

  DXGI_QUERY_VIDEO_MEMORY_INFO memory{};
  const auto nodeIndex = static_cast<UINT>(std::countr_zero(nodeMask));
  if (FAILED(adapter->QueryVideoMemoryInfo(
          nodeIndex, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memory))) {
    return false;
  }
  // Budget and CurrentUsage refer to this application process. This is not a
  // system-wide used/free VRAM counter. A successful zero-headroom observation
  // remains known and must not be replaced with a generous fallback value.
  snapshot.gpuBudgetBytes = boundedBytes(memory.Budget);
  snapshot.gpuUsageBytes = boundedBytes(memory.CurrentUsage);
  snapshot.gpuAvailableBytes = boundedBytes(
      memory.Budget > memory.CurrentUsage ? memory.Budget - memory.CurrentUsage
                                         : 0);
  snapshot.gpuSource = GpuProbeSource::DxgiProcessBudget;
  DXGI_ADAPTER_DESC1 description{};
  if (SUCCEEDED(adapter->GetDesc1(&description))) {
    snapshot.gpuDedicatedBytes = boundedBytes(description.DedicatedVideoMemory);
    snapshot.adapterName = QString::fromWCharArray(description.Description);
  }
  return true;
}
#endif

void probeNvx(QOpenGLContext *context, QOpenGLFunctions *functions,
              SystemResourceSnapshot &snapshot) {
  if (!context->hasExtension(QByteArrayLiteral("GL_NVX_gpu_memory_info"))) {
    return;
  }
  constexpr GLenum kDedicatedVideoMemoryNvx = 0x9047;
  constexpr GLenum kCurrentAvailableVideoMemoryNvx = 0x9049;
  GLint dedicatedKilobytes = -1;
  GLint availableKilobytes = -1;
  functions->glGetIntegerv(kDedicatedVideoMemoryNvx, &dedicatedKilobytes);
  functions->glGetIntegerv(kCurrentAvailableVideoMemoryNvx,
                           &availableKilobytes);
  if (dedicatedKilobytes <= 0 || availableKilobytes < 0) {
    return;
  }
  snapshot.gpuDedicatedBytes =
      static_cast<qint64>(dedicatedKilobytes) * 1024;
  snapshot.gpuAvailableBytes =
      static_cast<qint64>(availableKilobytes) * 1024;
  // NVX reports approximate unused dedicated memory associated with the
  // current context. It does not supply a DXGI process budget or process usage.
  snapshot.gpuBudgetBytes = 0;
  snapshot.gpuUsageBytes = 0;
  snapshot.gpuSource = GpuProbeSource::NvxApproximate;
}

} // namespace

SystemResourceSnapshot SystemResourceProbe::probe(QOpenGLContext *context) {
  SystemResourceSnapshot snapshot;
  probeSystemMemory(snapshot);
  if (context == nullptr || QOpenGLContext::currentContext() != context) {
    return snapshot;
  }
  QOpenGLFunctions *functions = context->functions();
  if (functions == nullptr) {
    return snapshot;
  }
  const GLubyte *renderer = functions->glGetString(GL_RENDERER);
  if (renderer != nullptr) {
    snapshot.adapterName = QString::fromLatin1(
        reinterpret_cast<const char *>(renderer));
  }
  // These Mesa CPU renderers have no dedicated GPU memory. Their NVX
  // extension may expose unsupported device-memory counters, so keep GPU
  // headroom unavailable while retaining the real system-memory measurement.
  // Do not generalize this to Mesa hardware drivers or known zero headroom.
  if (snapshot.adapterName.startsWith(QStringLiteral("llvmpipe"),
                                      Qt::CaseInsensitive) ||
      snapshot.adapterName.startsWith(QStringLiteral("softpipe"),
                                      Qt::CaseInsensitive)) {
    return snapshot;
  }
#ifdef Q_OS_WIN
  if (probeDxgi(context, functions, snapshot)) {
    return snapshot;
  }
#endif
  probeNvx(context, functions, snapshot);
  return snapshot;
}

} // namespace gsw
