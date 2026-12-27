"""Generate an isolated test translation unit for the opt-in navigation probe.

The production target never uses this file. TRIAL selects a simulated failure
of the optional floating-point pass. Only real Qt objects draw the scene.
"""
import sys
from pathlib import Path


source = Path(__file__).resolve().parents[2] / "src" / "NativeViewport.cpp"
text = source.read_text(encoding="utf-8")


def edit(original, replacement):
    global text
    if text.count(original) != 1:
        raise ValueError(f"Expected one source anchor for {original!r}")
    text = text.replace(original, replacement)


edit("namespace gsw {\n", '''namespace gsw {
struct ObservePickObjects {
  QOpenGLFunctions_3_3_Core *gl;
  GLuint target = 0, color = 0;
  GLint depth = 0;
  ~ObservePickObjects() {
    if (!target) return;
    const bool clean = !gl->glIsFramebuffer(target) && !gl->glIsTexture(color)
                       && (!depth || !gl->glIsRenderbuffer(depth));
    qInfo() << "RELEASE" << clean << target << color << depth;
    if (!clean) qFatal("pick objects survived the call");
  }
};
class TrialTarget : public QOpenGLFramebufferObject {
  const bool floating;
  const QByteArray mode = qgetenv("TRIAL");
public:
  TrialTarget(const QSize &size, const QOpenGLFramebufferObjectFormat &format)
      : QOpenGLFramebufferObject(size,format), floating(format.internalTextureFormat()==GL_RG32F) {
    qInfo() << "TARGET" << floating << mode;
  }
  bool isValid() const {
    return !(floating && mode=="invalid") && QOpenGLFramebufferObject::isValid();
  }
  bool bind() {
    return !(floating && mode=="bind") && QOpenGLFramebufferObject::bind();
  }
  Attachment attachment() const {
    return floating && mode=="nodepth" ? NoAttachment : QOpenGLFramebufferObject::attachment();
  }
};
''')
edit('std::optional<QOpenGLFramebufferObject> framebuffer',
     'ObservePickObjects observed{&desktopGl};\n    std::optional<TrialTarget> framebuffer')
edit('glViewport(mapping->viewportOrigin.x(), mapping->viewportOrigin.y(),',
     '''observed.target = framebuffer->handle();
      observed.color = framebuffer->texture();
      desktopGl.glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
            GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &observed.depth);
      if (!observed.target || !observed.color || !observed.depth) qFatal("unexpected capture");
      glViewport(mapping->viewportOrigin.x(), mapping->viewportOrigin.y(),''')
edit('maskAndDistance.resize(',
     'if (qgetenv("TRIAL")=="host") throw std::bad_alloc{};\n        maskAndDistance.resize(')
edit('maskAndDistance[2 * bestIndex + 1]',
     '(qgetenv("TRIAL")=="zero" ? 0.F : maskAndDistance[2 * bestIndex + 1])')

# CMake supplies the output directory in the disposable probe build.
output = Path(sys.argv[1]) / "NavigationFallbackProbe.cpp"
output.write_text(text, encoding="utf-8")
