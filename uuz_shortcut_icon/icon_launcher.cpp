#include "icon_launcher.h"

#include <QDebug>
#include <QFileDialog>
#include <QMessageBox>
#include <QScopeGuard>
#include <qt_windows.h>
#include <exdisp.h>
#include <shlobj.h>
#include <shldisp.h>
#include <wrl/client.h>

namespace {
using Microsoft::WRL::ComPtr;

// 桌面外壳也可能以管理员权限运行，此时不能把它当作普通用户使用。
bool hasStandardDesktop() {
  DWORD pid = 0;
  if (!GetWindowThreadProcessId(GetShellWindow(), &pid)) return false;
  HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!process) return false;
  const auto closeProcess = qScopeGuard([&] { CloseHandle(process); });
  HANDLE token = nullptr;
  if (!OpenProcessToken(process, TOKEN_QUERY, &token)) return false;
  const auto closeToken = qScopeGuard([&] { CloseHandle(token); });
  TOKEN_ELEVATION elevation{};
  DWORD size = 0;
  return GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size)
      && !elevation.TokenIsElevated;
}

// 使用桌面进程中的 Shell.Application。直接在本进程创建 Shell.Application 会继承提权。
HRESULT openFromDesktop(const wchar_t* path, const wchar_t* directory) {
  ComPtr<IShellWindows> windows;
  HRESULT hr = CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER,
                                IID_PPV_ARGS(&windows));
  if (FAILED(hr)) return hr;
  VARIANT location{}, empty{};
  location.vt = VT_I4;
  location.lVal = CSIDL_DESKTOP;
  long hwnd = 0;
  ComPtr<IDispatch> desktop;
  hr = windows->FindWindowSW(&location, &empty, SWC_DESKTOP, &hwnd, SWFO_NEEDDISPATCH, &desktop);
  if (hr != S_OK || !desktop) return FAILED(hr) ? hr : E_FAIL;

  ComPtr<IServiceProvider> services;
  hr = desktop.As(&services);
  if (FAILED(hr)) return hr;
  ComPtr<IShellBrowser> browser;
  hr = services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser));
  if (FAILED(hr)) return hr;
  ComPtr<IShellView> view;
  hr = browser->QueryActiveShellView(&view);
  if (FAILED(hr)) return hr;
  ComPtr<IDispatch> background;
  hr = view->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&background));
  if (FAILED(hr)) return hr;
  ComPtr<IShellFolderViewDual> folder;
  hr = background.As(&folder);
  if (FAILED(hr)) return hr;
  ComPtr<IDispatch> application;
  hr = folder->get_Application(&application);
  if (FAILED(hr) || !application) return FAILED(hr) ? hr : E_FAIL;
  ComPtr<IShellDispatch2> shell;
  hr = application.As(&shell);
  if (FAILED(hr)) return hr;

  BSTR file = SysAllocString(path);
  VARIANT workingDir{}, show{};
  workingDir.vt = VT_BSTR;
  workingDir.bstrVal = SysAllocString(directory);
  const auto cleanup = qScopeGuard([&] { SysFreeString(file); VariantClear(&workingDir); });
  if (!file || !workingDir.bstrVal) return E_OUTOFMEMORY;
  show.vt = VT_I4;
  show.lVal = SW_SHOWNORMAL;
  return shell->ShellExecute(file, empty, workingDir, empty, show);
}

HRESULT openElevated(const wchar_t* path, const wchar_t* directory) {
  SHELLEXECUTEINFOW info{sizeof(info)};
  info.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
  info.lpFile = path;
  info.lpDirectory = directory;
  info.lpVerb = L"runas";
  info.nShow = SW_SHOWNORMAL;
  if (ShellExecuteExW(&info)) return S_OK;
  const DWORD error = GetLastError();
  // 普通文档通常没有 runas 动词，由已提权的主程序调用默认关联应用。
  if (error != ERROR_NO_ASSOCIATION || !IsUserAnAdmin()) return HRESULT_FROM_WIN32(error);
  info.lpVerb = nullptr;
  return ShellExecuteExW(&info) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

void browseElevated(const QString& directory) {
  // Explorer 会复用普通权限的窗口，改用当前管理员进程中的文件浏览器。
  auto* dialog = new QFileDialog;
  dialog->setOption(QFileDialog::DontUseNativeDialog);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setAttribute(Qt::WA_QuitOnClose, false);
  dialog->setWindowTitle(QObject::tr("以管理员身份浏览文件夹"));
  dialog->setFileMode(QFileDialog::ExistingFile);
  dialog->setDirectory(directory);
  dialog->setLabelText(QFileDialog::Accept, QObject::tr("以管理员身份打开"));
  QObject::connect(dialog, &QFileDialog::fileSelected, dialog, [](const QString& selected) {
    IconLauncher::open(selected, {}, true);
  });
  dialog->show();
}

HRESULT launch(const QFileInfo& target, bool runAsAdmin) {
  qInfo() << "Starting process:" << target.filePath() << "runAsAdmin:" << runAsAdmin;
  const auto path = QDir::toNativeSeparators(target.absoluteFilePath()).toStdWString();
  const auto directory = QDir::toNativeSeparators(target.absolutePath()).toStdWString();
  if (!runAsAdmin) return openFromDesktop(path.c_str(), directory.c_str());
  if (target.isDir()) {
    if (!IsUserAnAdmin()) return E_ACCESSDENIED;
    browseElevated(target.isShortcut() ? target.symLinkTarget() : target.absoluteFilePath());
    return S_OK;
  }
  return openElevated(path.c_str(), directory.c_str());
}
}

bool IconLauncher::open(const QString& path, const QString& originalPath, bool runAsAdmin) {
  if (!runAsAdmin && !hasStandardDesktop()) {
    QMessageBox::warning(nullptr, QObject::tr("无法以普通权限打开"),
                         QObject::tr("未找到普通权限的桌面资源管理器。请检查资源管理器是否正常运行。"));
    return false;
  }
  const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const auto uninit = qScopeGuard([&] { if (SUCCEEDED(init)) CoUninitialize(); });
  HRESULT hr = init;
  if (SUCCEEDED(init)) {
    QFileInfo target(path);
    // 优先保留快捷方式本身的参数和起始目录。仅在路径失效时尝试原目标。
    const bool hasFallback = !originalPath.isEmpty() && originalPath != path;
    if (!target.exists() && hasFallback) target.setFile(originalPath);
    hr = launch(target, runAsAdmin);
    if ((hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) || hr == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND))
        && hasFallback && target.filePath() != originalPath) {
      hr = launch(QFileInfo(originalPath), runAsAdmin);
    }
  }
  if (hr == S_OK) return true;
  if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return false;
  qWarning() << "启动失败" << path << "runAsAdmin" << runAsAdmin << Qt::hex << hr;
  QMessageBox::warning(nullptr, QObject::tr("启动失败"),
      (runAsAdmin ? QObject::tr("无法以管理员身份打开 %1。") : QObject::tr("无法以普通权限打开 %1。"))
      .arg(path) + QObject::tr("\n请检查路径和文件关联。错误码 0x%1").arg(quint32(hr), 8, 16, QChar('0')));
  return false;
}
