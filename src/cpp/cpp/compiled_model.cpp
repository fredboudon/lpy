// SPDX-License-Identifier: GPL-2.0-or-later
#include "compiled_model.h"

#include <QFileInfo>
#include <QProcess>
#include <filesystem>
#include <fstream>

namespace lpy::cpp::detail {

CompiledModel::CompiledModel(const SourceModel& model)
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
        writeSource(output, model);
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
    const QStringList arguments = msvc
        ? QStringList{"/nologo", "/std:c++17", "/EHsc", "/LD", source, "/Fe:" + target}
        : QStringList{"-std=c++17", "-shared", "-fPIC", "-fvisibility=hidden", source, "-o", target};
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
