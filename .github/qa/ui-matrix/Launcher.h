// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Evidence.h"
#include <iterator>
#include <qt_windows.h>

namespace matrix {
// Exercise only a disposable copy in a test-owned folder with no valid slot.
// PrintWindow targets its own message box, never the desktop or another process.
inline void launcher(Evidence &e,QTemporaryDir &temp) {
  const auto file=QStringLiteral("Gaussian Scene Workbench Launcher.exe");
  const auto path=temp.filePath("broken/bin/"+file);
  if(!e.check(QDir().mkpath(QFileInfo(path).absolutePath()) &&
      QFile::copy(QDir(QCoreApplication::applicationDirPath()).filePath(file),path),"copy isolated launcher"))return;
  // NativeLauncher reads the per-user registry locale. Only run on an ephemeral
  // hosted user profile and restore even its prior language before returning.
  QSettings prefs(QSettings::NativeFormat,QSettings::UserScope,"GaussianSceneWorkbench","Gaussian Scene Workbench");
  const auto prior=prefs.value("ui/language");
  prefs.setValue("ui/language",AppLanguage::current());prefs.sync();
  QProcess process;
  process.start(path,QStringList{});
  const bool started=process.waitForStarted(5000);
  HWND h=nullptr;
  const auto locate=[&]{
    if(process.state()==QProcess::NotRunning)return false;
    HWND cur=nullptr;
    while((cur=FindWindowExW(nullptr,cur,L"#32770",nullptr))){
      DWORD pid=0;GetWindowThreadProcessId(cur,&pid);
      if(pid==process.processId() && IsWindowVisible(cur)){h=cur;return true;}
    }
    return false;
  };
  const bool found=started && until(locate,12000);
  if(prior.isValid())prefs.setValue("ui/language",prior);else prefs.remove("ui/language");
  prefs.sync();
  if(!e.check(found,"isolated launcher shows error"))return;
  QTest::qWait(130);
  wchar_t title[256]{};
  GetWindowTextW(h,title,256);
  if (!e.check(QString::fromWCharArray(title)==QCoreApplication::translate("Workbench","无法启动软件"),
               "localized launcher title")) return;
  RECT rect{}; GetClientRect(h,&rect);
  DWORD pid=0; GetWindowThreadProcessId(h,&pid);
  if(e.check(pid==process.processId() && rect.right>50 && rect.bottom>30 &&
             rect.right<4000 && rect.bottom<2000,"owned message box only")){
    const int width=rect.right,height=rect.bottom;
    BITMAPINFO bmi{};bmi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth=width;bmi.bmiHeader.biHeight=-height;
    bmi.bmiHeader.biPlanes=1;bmi.bmiHeader.biBitCount=32;bmi.bmiHeader.biCompression=BI_RGB;
    HDC dc=CreateCompatibleDC(nullptr);
    void *bits=nullptr;
    HBITMAP bitmap=CreateDIBSection(dc,&bmi,DIB_RGB_COLORS,&bits,nullptr,0);
    if(e.check(dc && bitmap && bits,"launcher image allocation")){
      const auto previous=SelectObject(dc,bitmap);
      if(e.check(PrintWindow(h,dc,PW_CLIENTONLY),"owned client capture")){
        GdiFlush();
        QImage image(static_cast<const uchar *>(bits),width,height,width*4,QImage::Format_RGB32);
        const auto target=e.root.filePath("launcher-error.png");
        const auto first=image.pixel(0,0);
        int ink=0;for(int y=0;y<height;++y)for(int x=0;x<width;++x)ink+=image.pixel(x,y)!=first;
        if(e.check(ink>100 && image.save(target),"nonblank Win32 error pixels"))
          e.images.append(QJsonObject{{"image","launcher-error.png"},{"sha256",sha(bytes(target))},
              {"mode","PrintWindow-owned-launcher-client"},{"locale",AppLanguage::current()},
              {"pixels",QJsonArray{width,height}}});
      }
      SelectObject(dc,previous);
    }
    if(bitmap)DeleteObject(bitmap);
    if(dc)DeleteDC(dc);
    // A visible message box need not have a ready button yet. Only address
    // its single visible push button, never a command on the parent window.
    HWND ok=nullptr;
    const auto ready=[&] {
      DWORD owner=0;
      GetWindowThreadProcessId(h,&owner);
      if (!owner || owner!=pid || owner!=process.processId() || !IsWindowVisible(h)) return false;
      HWND child=nullptr;
      ok=nullptr;
      while ((child=FindWindowExW(h,child,L"Button",nullptr))) {
        if (!IsWindowVisible(child)) continue;
        if (ok) return false;
        ok=child;
      }
      DWORD childPid=0;
      if (!ok || !GetWindowThreadProcessId(ok,&childPid) || childPid!=owner ||
          GetParent(ok)!=h || !IsChild(h,ok) || !IsWindowEnabled(ok)) return false;
      // The host's native caption is independent of the Workbench locale.
      wchar_t caption[64]{};
      DWORD_PTR length=0;
      if (!SendMessageTimeoutW(ok,WM_GETTEXT,std::size(caption),reinterpret_cast<LPARAM>(caption),
                               SMTO_ABORTIFHUNG|SMTO_BLOCK,500,&length) || !length) return false;
      const auto label=QString::fromWCharArray(caption).remove('&').trimmed();
      return GetDlgCtrlID(ok)==IDOK || label.compare("OK",Qt::CaseInsensitive)==0;
    };
    const bool foundButton=until(ready);
    qInfo() << "LAUNCHER_BUTTON ready" << foundButton << "id" << (ok?GetDlgCtrlID(ok):0)
            << "enabled" << bool(ok && IsWindowEnabled(ok));
    if (!e.check(foundButton,"unique enabled OK in the owned launcher dialog")) return;
    DWORD_PTR response=0;
    const bool delivered=SendMessageTimeoutW(ok,BM_CLICK,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,
                                             2000,&response)!=0;
    e.check(delivered,"click actual owned OK button");
  }
  const bool finished=until([&]{return process.state()==QProcess::NotRunning;},10000);
  qInfo() << "LAUNCHER_EXIT dismissed" << !IsWindow(h) << "finished" << finished
          << "code" << (finished?process.exitCode():-1);
  e.check(finished && !IsWindow(h),"launcher error dialog dismissed and process finished");
  e.check(finished && process.exitStatus()==QProcess::NormalExit && process.exitCode()==2,
          "invalid installation returns explicit failure");
  e.check(!QFileInfo::exists(temp.filePath("broken/current.json")),"no installation created");
}
} // namespace matrix
