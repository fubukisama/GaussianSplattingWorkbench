#include "GaussianGpuBuffer.h"
#include <array>
#include <algorithm>
#include <limits>

namespace gsw {
void GaussianGpuBuffer::initialize() {
  if (mVertexArray) return;
  initializeOpenGLFunctions();
  glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &mMaxTexels);
  glGenBuffers(3, mBuffers);
  glGenTextures(3, mTextures);
  glGenVertexArrays(1, &mVertexArray);
}

void GaussianGpuBuffer::release() {
  if (!mVertexArray) return;
  glDeleteVertexArrays(1, &mVertexArray);
  glDeleteTextures(3, mTextures);
  glDeleteBuffers(3, mBuffers);
  mVertexArray = 0;
  std::fill(std::begin(mBuffers), std::end(mBuffers), 0);
  std::fill(std::begin(mTextures), std::end(mTextures), 0);
  mMaxTexels = 0;
  clear();
  mClearPending = false; // the GL buffers have already been deleted
}

void GaussianGpuBuffer::clear() {
  // An empty initializer list may retain capacity or detach a shared
  // vector. Drop ownership, including sort scratch, on clear and release.
  mVertices = QVector<PointCloudVertex>{};
  mOrder = QVector<quint32>{};
  mSh = {};
  mSelected = {};
  mShReady = mShPending = false;
  mSorter = GaussianDepthSorter{};
  mAttributesPending = mOrderPending = false;
  mClearPending = true;
}

bool GaussianGpuBuffer::supports(qsizetype count) const {
  return mVertexArray && count > 0 && count <= mMaxTexels / 4 &&
      count <= std::numeric_limits<GLsizei>::max();
}

void GaussianGpuBuffer::setVertices(const QVector<PointCloudVertex> &vertices,
    const GaussianShData &sh, const QBitArray &selected) {
  if (mSh.degree != sh.degree || mSh.coefficients.constData() != sh.coefficients.constData()) {
    mSh = sh;
    mShPending = true;
    mShReady = false;
  }
  mSelected = selected;
  mVertices = vertices;
  mClearPending = false;
  mAttributesPending = true;
}

void GaussianGpuBuffer::sort(const QVector3D &forward) {
  static const bool shareOrder = qgetenv("GSW_SHARE_GAUSSIAN_ORDER") == "1";
  if (shareOrder) {
    // Drop the previous read-only alias before the sorter writes again.
    // Upload and inspection use const access, so Qt need not detach a copy.
    mOrder = QVector<quint32>{};
    mOrder = mSorter.sortIndices(mVertices, forward);
  } else {
    const auto &indices = mSorter.sortIndices(mVertices, forward);
    mOrder.resize(indices.size());
    std::copy(indices.cbegin(), indices.cend(), mOrder.begin());
  }
  mOrderPending = true;
}

QVector<quint32> GaussianGpuBuffer::renderedSourceIndices(bool indexed) const {
  QVector<quint32> result;
  result.reserve(mVertices.size());
  if (indexed) {
    for (const auto index : mOrder) result.append(mVertices.at(index).sourceIndex);
  } else {
    for (const auto &vertex : mVertices) result.append(vertex.sourceIndex);
  }
  return result;
}

using PackedVertex = std::array<float, 16>;

bool GaussianGpuBuffer::canUploadSh() const {
  const qsizetype texels = mSh.coefficients.size() / 3;
  return mSh.degree >= 0 && texels > 0 && texels <= mMaxTexels;
}

void GaussianGpuBuffer::accountStorage(GaussianMemory &usage, GaussianBufferBytes requests,
    const QVector<PointCloudVertex> &pending, const GaussianShData &sh) const {
  // The scene's pending vertices and SH sidecar are in the shared ledger.
  // After point upload drops its alias, the renderer can be the only owner.
  if (!mVertices.isSharedWith(pending)) usage.capacity(usage.vertexRam, mVertices);
  if (!mSh.coefficients.isSharedWith(sh.coefficients)) usage.capacity(usage.vertexRam, mSh.coefficients);
  if (!mSh.sourceIndices.isSharedWith(sh.sourceIndices)) usage.capacity(usage.vertexRam, mSh.sourceIndices);
  mSorter.accountStorage(usage, &mOrder);

  for (const auto bytes : {requests.attributes, requests.order, requests.sh})
    usage.add(usage.requestedGpu, bytes);
  if (mVertexArray) {
    if (mClearPending) requests = {};
    if (mAttributesPending) {
      requests.attributes = 0;
      usage.add(requests.attributes, mVertices.size(), sizeof(PackedVertex));
      usage.add(usage.pendingGpu, requests.attributes);
      // Packing is local to upload(). Layers are processed serially.
      usage.largestPacking = std::max(usage.largestPacking, requests.attributes);
    }
    if (mOrderPending) {
      requests.order = 0;
      usage.add(requests.order, mOrder.size(), sizeof(quint32));
      usage.add(usage.pendingGpu, requests.order);
    }
    if (mShPending) {
      requests.sh = 0;
      if (canUploadSh()) usage.add(requests.sh, mSh.coefficients.size(), sizeof(float));
      usage.add(usage.pendingGpu, requests.sh);
    }
  }
  usage.add(usage.target.attributes, requests.attributes);
  usage.add(usage.target.order, requests.order);
  usage.add(usage.target.sh, requests.sh);
  for (const auto bytes : {requests.attributes, requests.order, requests.sh})
    usage.add(usage.targetGpu, bytes);
}

void GaussianGpuBuffer::upload(GaussianBufferBytes *requests) {
  if (!mVertexArray) return;
  if (mClearPending) {
    for (GLuint buffer : mBuffers) {
      glBindBuffer(GL_TEXTURE_BUFFER, buffer);
      glBufferData(GL_TEXTURE_BUFFER, 0, nullptr, GL_STATIC_DRAW);
    }
    if (requests) *requests = {};
    mClearPending = false;
  }
  if (mAttributesPending) {
    // RGBA32F is available in desktop GL 3.3. Four texels retain all 14 float
    // attributes losslessly; the source index stays on the CPU for editing.
    QVector<PackedVertex> packed(mVertices.size());
    auto *out = packed.data();
    const auto &sources = mSh.sourceIndices;
    qsizetype cursor = 0;
    const bool sourceOrder = std::is_sorted(mVertices.cbegin(), mVertices.cend(),
        [](const auto &a, const auto &b) { return a.sourceIndex < b.sourceIndex; });
    for (qsizetype i = 0; i < mVertices.size(); ++i) {
      const auto &v = mVertices.at(i);
      // Resident order is monotonic; compatibility rendering sorts vertices.
      if (cursor >= sources.size() || sources.at(cursor) != v.sourceIndex) {
        if (sourceOrder && cursor < sources.size() && sources.at(cursor) < v.sourceIndex)
          while (cursor < sources.size() && sources.at(cursor) < v.sourceIndex) ++cursor;
        else
          cursor = std::lower_bound(sources.cbegin(), sources.cend(), v.sourceIndex) - sources.cbegin();
      }
      const float shIndex = cursor < sources.size() && sources.at(cursor) == v.sourceIndex
          ? static_cast<float>(cursor) : -1.0F;
      const bool selected = v.sourceIndex < mSelected.size() && mSelected.testBit(v.sourceIndex);
      out[i] = {v.x, v.y, v.z, v.opacity, v.red, v.green, v.blue, v.scaleX,
                v.scaleY, v.scaleZ, v.rotationW, v.rotationX,
                v.rotationY, v.rotationZ, shIndex, selected ? 1.0F : 0.0F};
      ++cursor;
    }
    glBindBuffer(GL_TEXTURE_BUFFER, mBuffers[0]);
    const auto bytes = packed.size() * sizeof(packed[0]);
    glBufferData(GL_TEXTURE_BUFFER, bytes, packed.constData(), GL_STATIC_DRAW);
    if (requests) requests->attributes = bytes;
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_BUFFER, mTextures[0]);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, mBuffers[0]);
    mAttributesPending = false;
    ++mAttributeUploads;
  }
  if (mShPending) {
    mShReady = canUploadSh();
    glBindBuffer(GL_TEXTURE_BUFFER, mBuffers[2]);
    // Allocation errors must not turn into out-of-range shader reads.
    for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) {}
    const auto bytes = mShReady ? mSh.coefficients.size() * sizeof(float) : 0;
    glBufferData(GL_TEXTURE_BUFFER, bytes, mShReady ? mSh.coefficients.constData() : nullptr, GL_STATIC_DRAW);
    if (requests) requests->sh = bytes;
    mShReady = glGetError() == GL_NO_ERROR && mShReady;
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_BUFFER, mTextures[2]);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGB32F, mBuffers[2]);
    mShPending = false;
    ++mShUploads;
  }
  if (mOrderPending) {
    glBindBuffer(GL_TEXTURE_BUFFER, mBuffers[1]);
    const auto bytes = mOrder.size() * sizeof(quint32);
    glBufferData(GL_TEXTURE_BUFFER, bytes, mOrder.constData(), GL_STREAM_DRAW);
    if (requests) requests->order = bytes;
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_BUFFER, mTextures[1]);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_R32UI, mBuffers[1]);
    mOrderPending = false;
    ++mOrderUploads;
  }
  glBindBuffer(GL_TEXTURE_BUFFER, 0);
  glActiveTexture(GL_TEXTURE0);
}

void GaussianGpuBuffer::bind() {
  bindTextures();
  glBindVertexArray(mVertexArray);
}

void GaussianGpuBuffer::bindTextures() {
  glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_BUFFER, mTextures[0]);
  glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_BUFFER, mTextures[1]);
  glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_BUFFER, mTextures[2]);
  glActiveTexture(GL_TEXTURE0);
}

void GaussianGpuBuffer::unbind() {
  glBindVertexArray(0);
  unbindTextures();
}

void GaussianGpuBuffer::unbindTextures() {
  glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_BUFFER, 0);
  glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_BUFFER, 0);
  glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_BUFFER, 0);
  glActiveTexture(GL_TEXTURE0);
}
}
