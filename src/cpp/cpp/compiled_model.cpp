// SPDX-License-Identifier: GPL-2.0-or-later
#include "compiled_model.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <filesystem>
#include <fstream>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace lpy::cpp::detail {

namespace {

const char modelLibraryAnchor = 0;

QString modelLibraryPath()
{
#ifdef Q_OS_WIN
    HMODULE library = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&modelLibraryAnchor), &library)) return {};
    std::wstring path(32768, L'\0');
    const auto size = GetModuleFileNameW(library, path.data(), static_cast<DWORD>(path.size()));
    if (size == 0 || size >= path.size()) return {};
    path.resize(size);
    return QString::fromStdWString(path);
#else
    Dl_info info{};
    return dladdr(&modelLibraryAnchor, &info) && info.dli_fname
        ? QFile::decodeName(info.dli_fname) : QString{};
#endif
}

QString modelIncludeDirectory()
{
    const auto library = modelLibraryPath();
    if (!library.isEmpty()) {
        const auto installed = QFileInfo(library).absoluteDir().filePath("../include");
        if (QFileInfo::exists(QDir(installed).filePath("lpy/model/model.h"))) return QDir::cleanPath(installed);
    }
    const auto buildHeaders = QString::fromUtf8(LPY_MODEL_BUILD_INCLUDE_DIR);
    if (QFileInfo::exists(QDir(buildHeaders).filePath("lpy/model/model.h"))) return buildHeaders;
    throw std::runtime_error("Cannot find LPy model headers (lpy/model/model.h)");
}

} // namespace

CompiledModel::CompiledModel(const SourceModel& model, std::string_view sourceLabel)
{
    if (!directory_.isValid()) throw std::runtime_error("cannot create temporary build directory");
    const auto source = directory_.filePath("model.cpp");
#if defined(Q_OS_WIN)
    const auto target = directory_.filePath("model.dll");
#elif defined(Q_OS_MACOS)
    const auto target = directory_.filePath("model.dylib");
#else
    const auto target = directory_.filePath("model.so");
#endif
    {
        std::ofstream output(std::filesystem::u8path(source.toUtf8().constData()));
        writeSource(output, model, sourceLabel);
        output.close();
        if (!output) throw std::runtime_error("cannot write generated C++");
    }

    auto compiler = qEnvironmentVariable("CXX");
    if (compiler.isEmpty()) {
#ifdef _MSC_VER
        compiler = "cl";
#else
        compiler = "c++";
#endif
    }
    const auto name = QFileInfo(compiler).completeBaseName().toLower();
    const bool msvc = name == "cl" || name == "clang-cl";
    const auto includeDirectory = modelIncludeDirectory();
    const QStringList arguments = msvc
        ? QStringList{"/nologo", "/std:c++17", "/utf-8", "/EHsc", "/LD", "/I" + includeDirectory, source, "/Fe:" + target}
        : QStringList{"-std=c++17", "-shared", "-fPIC", "-fvisibility=hidden", "-I", includeDirectory, source, "-o", target};
    QProcess process;
    process.setWorkingDirectory(directory_.path());
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(compiler, arguments);
    if (!process.waitForStarted())
        throw std::runtime_error("cannot start C++ compiler '" + compiler.toStdString() +
                                 "': " + process.errorString().toStdString());
    if (!process.waitForFinished(-1) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        throw std::runtime_error("C++ compilation failed:\n" + process.readAll().toStdString());

    library_.setFileName(target);
    if (!library_.load()) throw std::runtime_error(library_.errorString().toStdString());
}

CompiledModel::~CompiledModel() { library_.unload(); }

} // namespace lpy::cpp::detail
