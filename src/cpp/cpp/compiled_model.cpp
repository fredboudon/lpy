// SPDX-License-Identifier: GPL-2.0-or-later
#include "compiled_model.h"
#include "runtime_graphic.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <filesystem>
#include <fstream>
#include <limits>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <dlfcn.h>
#include <signal.h>
#include <unistd.h>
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

QString libraryPath(const QTemporaryDir& directory)
{
#if defined(Q_OS_WIN)
    return directory.filePath("model.dll");
#elif defined(Q_OS_MACOS)
    return directory.filePath("model.dylib");
#else
    return directory.filePath("model.so");
#endif
}

// Put the driver and its subprocesses in their own group on Unix. Killing
// only the driver otherwise leaves cc1 or the linker writing to a deleted dir.
class CompilerProcess : public QProcess {
public:
#if defined(Q_OS_UNIX) && QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    CompilerProcess() { setChildProcessModifier([] { ::setpgid(0, 0); }); }
#elif defined(Q_OS_UNIX)
    void setupChildProcess() override { ::setpgid(0, 0); }
#endif
#ifdef Q_OS_UNIX
    void stop() {
        const auto pid = processId();
        if (pid > 0) ::kill(-pid, SIGKILL);
        kill();
        waitForFinished(-1);
    }
#endif
};

enum class CompilerStyle { Gnu, Msvc, ClangCl };

CompilerStyle compilerStyle(const QString& compiler)
{
    const auto name = QFileInfo(compiler).completeBaseName().toLower();
    if (name == "cl") return CompilerStyle::Msvc;
    if (name == "clang-cl") return CompilerStyle::ClangCl;
    return CompilerStyle::Gnu;
}

std::string compilerOutputUtf8(const QByteArray& output, CompilerStyle style)
{
    // The exception text crosses the Python binding as UTF-8. Preserve UTF-8
    // diagnostics as-is, but never forward undecoded compiler output bytes.
    const auto utf8 = QString::fromUtf8(output);
    if (utf8.toUtf8() == output) return utf8.toStdString();
#ifdef Q_OS_WIN
    if (style != CompilerStyle::Gnu && output.size() <= (std::numeric_limits<int>::max)()) {
        // MSVC writes diagnostics in the OEM code page when redirected, even
        // when /utf-8 selects the source and execution character sets.
        const auto size = static_cast<int>(output.size());
        const auto count = MultiByteToWideChar(CP_OEMCP, 0, output.constData(), size, nullptr, 0);
        if (count > 0) {
            std::wstring wide(count, L'\0');
            if (MultiByteToWideChar(CP_OEMCP, 0, output.constData(), size, wide.data(), count) == count)
                return QString::fromStdWString(wide).toStdString();
        }
    }
#else
    (void)style;
#endif
    return QString::fromLocal8Bit(output).toStdString();
}

void runCompiler(const QString& compiler, const QStringList& arguments, const QDir& workingDirectory,
                 const QProcessEnvironment& environment, const std::atomic<bool>& cancelled)
{
    if (cancelled) throw std::runtime_error("C++ compilation cancelled");
    CompilerProcess process;
    process.setWorkingDirectory(workingDirectory.path());
    process.setProcessEnvironment(environment);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(compiler, arguments);
    if (!process.waitForStarted())
        throw std::runtime_error("cannot start C++ compiler '" + compiler.toStdString() +
                                 "': " + process.errorString().toStdString());
    while (!process.waitForFinished(50)) {
#ifdef Q_OS_UNIX
        if (cancelled) {
            process.stop();
            throw std::runtime_error("C++ compilation cancelled");
        }
#endif
        // On Windows let the driver finish so its children stop using the
        // build directory before the cancelled worker destroys it.
        if (process.error() != QProcess::Timedout)
            throw std::runtime_error("C++ compilation failed: " + process.errorString().toStdString());
    }
    if (cancelled) throw std::runtime_error("C++ compilation cancelled");
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        throw std::runtime_error("C++ compilation failed:\n" + compilerOutputUtf8(process.readAll(), compilerStyle(compiler)));
}

QStringList compilerFlags(CompilerStyle style)
{
    if (style == CompilerStyle::Gnu)
        return {"-std=c++17", "-shared", "-fPIC", "-fvisibility=hidden"};
    return {"/nologo", "/std:c++17", "/utf-8", "/EHsc", "/LD"};
}

QByteArray digest(const QString& path, const std::atomic<bool>& cancelled)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly)) return {};
    char buffer[65536];
    for (qint64 size; (size = file.read(buffer, sizeof(buffer))) != 0;) {
        if (size < 0 || cancelled) return {};
        hash.addData(buffer, size);
    }
    return hash.result();
}

} // namespace

Compiler::Compiler()
    : environment_(QProcessEnvironment::systemEnvironment()), includeDirectory_(modelIncludeDirectory())
{
    auto command = environment_.value("CXX");
    if (command.isEmpty()) {
#ifdef _MSC_VER
        command = "cl";
#else
        command = "c++";
#endif
    }
    compiler_ = QDir::fromNativeSeparators(command).contains('/')
        ? QFileInfo(command).absoluteFilePath() : QStandardPaths::findExecutable(command);
    if (compiler_.isEmpty()) compiler_ = command;
}

void Compiler::preprocess(const QDir& input, const QString& output, const std::atomic<bool>& cancelled) const
{
    const auto style = compilerStyle(compiler_);
    const auto source = input.filePath("model.cpp");
    auto arguments = compilerFlags(style);
    if (style == CompilerStyle::Gnu) {
        arguments << "-I" << includeDirectory_ << "-E" << source << "-o" << output;
    } else {
        arguments << "/I" + includeDirectory_ << "/P" << "/Fi" + output << source;
    }
    runCompiler(compiler_, arguments, input, environment_, cancelled);
}

bool Compiler::isCurrent(const Compiler& candidate, const QTemporaryDir& directory,
                         const std::atomic<bool>& cancelled) const
{
    if (!canTrackDependencies() || cancelled || environment_ != candidate.environment_ ||
        compiler_ != candidate.compiler_ || includeDirectory_ != candidate.includeDirectory_) return false;
    if (digest(candidate.compiler_, cancelled) != compilerDigest_ || cancelled) return false;
    QTemporaryDir output;
    if (!output.isValid()) return false;
    try {
        // Repeat preprocessing at the original source path: this captures
        // transitive includes, shadowed headers and __has_include, without
        // relying on dependency manifests or filesystem timestamps.
        const auto snapshot = output.filePath("model.ii");
        candidate.preprocess(QDir(directory.filePath("input")), snapshot, cancelled);
        return digest(snapshot, cancelled) == preprocessedDigest_ &&
               digest(candidate.compiler_, cancelled) == compilerDigest_ && !cancelled;
    } catch (const std::runtime_error&) {
        return false;
    }
}

std::unique_ptr<QTemporaryDir> Compiler::compile(const SourceModel& model, std::string_view sourceLabel,
                                                  const std::atomic<bool>& cancelled, bool trackDependencies)
{
    auto directory = std::make_unique<QTemporaryDir>();
    if (!directory->isValid()) throw std::runtime_error("cannot create temporary build directory");
    const auto style = compilerStyle(compiler_);
    const bool msvcOptions = style != CompilerStyle::Gnu;
    // Implicit CL arguments can force headers or change compilation mode on
    // either invocation. Preserve their behavior in a single untracked build.
    const bool snapshot = trackDependencies &&
        (!msvcOptions || (environment_.value("CL").isEmpty() && environment_.value("_CL_").isEmpty()));
    const QDir build(directory->path());
    const QDir input(snapshot ? directory->filePath("input") : directory->path());
    if (snapshot && !build.mkdir("input")) throw std::runtime_error("cannot create temporary source directory");
    const auto source = input.filePath("model.cpp");
    const auto target = libraryPath(*directory);
    {
        std::ofstream output(std::filesystem::u8path(source.toUtf8().constData()));
        writeSource(output, model, sourceLabel);
        output.close();
        if (!output) throw std::runtime_error("cannot write generated C++");
    }
    auto arguments = compilerFlags(style);
    if (snapshot) {
        compilerDigest_ = digest(compiler_, cancelled);
        const auto preprocessed = directory->filePath("model.ii");
        preprocess(input, preprocessed, cancelled);
        preprocessedDigest_ = digest(preprocessed, cancelled);
        if (cancelled) throw std::runtime_error("C++ compilation cancelled");
        if (preprocessedDigest_.isEmpty() || QFileInfo(preprocessed).size() == 0)
            throw std::runtime_error("C++ compilation failed: cannot read preprocessed source");
        // Build from the same preprocessing pass that produced the cache
        // fingerprint, even if a header changes before the driver starts.
        if (msvcOptions) arguments << "/TP";
        arguments << preprocessed;
    } else {
        if (msvcOptions) arguments << "/I" + includeDirectory_;
        else arguments << "-I" << includeDirectory_;
        arguments << source;
    }
    if (msvcOptions) arguments << "/Fe:" + target;
    else arguments << "-o" << target;
    runCompiler(compiler_, arguments, build, environment_, cancelled);
    if (snapshot) {
        // A compiler replaced during the build must not validate this artifact.
        if (digest(compiler_, cancelled) != compilerDigest_) compilerDigest_.clear();
        QFile::remove(directory->filePath("model.ii"));
    }
    return directory;
}

std::unique_ptr<QTemporaryDir> CompiledModel::copyLibrary(const QTemporaryDir& from)
{
    // A distinct path and file identity prevent the loader from sharing the
    // previous model's mutable globals. Each model owns its copy until unload.
    auto copy = std::make_unique<QTemporaryDir>();
    if (!copy->isValid()) throw std::runtime_error("cannot create temporary library directory");
    QFile library(libraryPath(from));
    if (!library.copy(libraryPath(*copy)))
        throw std::runtime_error("cannot copy model library: " + library.errorString().toStdString());
    return copy;
}

CompiledModel::CompiledModel(std::unique_ptr<QTemporaryDir> directory) : directory_(std::move(directory))
{
    library_.setFileName(libraryPath(*directory_));
    if (!library_.load()) throw std::runtime_error(library_.errorString().toStdString());
    try {
        readRuntimeParameter_ = resolve<ReadRuntimeParameter>("lpy_runtime_parameter_read");
        writeRuntimeParameters_ = resolve<WriteRuntimeParameters>("lpy_runtime_parameters_write");
        RuntimeParameterView view{};
        const void* slot = nullptr;
        while ((slot = readRuntimeParameter_(slot, &view))) {
            const std::string name(view.name);
            if (!view.validDefault)
                throw std::invalid_argument("Invalid default for runtime parameter '" + name + "'");
            if (!runtimeParameterSlots_.emplace(name, ParameterSlot{slot, view.graphicKind}).second)
                throw std::invalid_argument("Duplicate runtime parameter '" + name + "'");
        }
    } catch (...) {
        library_.unload();
        throw;
    }
}

namespace {
core::RuntimeParameterValue runtimeParameterValue(ScalarView view, GraphicKind kind)
{
    switch (view.kind) {
    case ScalarKind::Boolean: return view.boolean;
    case ScalarKind::Signed: return view.signedInteger;
    case ScalarKind::Unsigned: return view.unsignedInteger;
    case ScalarKind::Real: return view.real;
    case ScalarKind::Text: return std::string(view.text, view.textSize);
    case ScalarKind::Object:
        return core::RuntimeGraphic{kind, view.object ? RuntimeGraphicData::get(*view.object).object->deepcopy()
                                                     : PGL::SceneObjectPtr{}};
    default: throw std::runtime_error("Invalid type in runtime parameter descriptor");
    }
}
} // namespace

std::vector<core::RuntimeParameterInfo> CompiledModel::runtimeParameters() const
{
    std::vector<core::RuntimeParameterInfo> parameters;
    parameters.reserve(runtimeParameterSlots_.size());
    RuntimeParameterView view{};
    const void* slot = nullptr;
    while ((slot = readRuntimeParameter_(slot, &view))) {
        parameters.push_back({view.name, runtimeParameterValue(view.defaultValue, view.graphicKind),
                              runtimeParameterValue(view.value, view.graphicKind)});
    }
    return parameters;
}

void CompiledModel::setRuntimeParameters(const core::RuntimeParameterValues& values)
{
    if (values.empty()) return;
    std::vector<RuntimeParameterUpdate> updates;
    std::vector<ObjectValue> graphics;
    std::vector<const std::string*> names;
    updates.reserve(values.size());
    names.reserve(values.size());
    for (const auto& [name, value] : values) {
        const auto slot = runtimeParameterSlots_.find(name);
        if (slot == runtimeParameterSlots_.end())
            throw std::invalid_argument("Unknown runtime parameter '" + name + "'");
        updates.push_back({slot->second.address, std::visit([&, &parameterName = name](const auto& scalar) {
            if constexpr (std::is_same_v<std::decay_t<decltype(scalar)>, core::RuntimeGraphic>) {
                const auto kind = slot->second.graphicKind;
                if (kind == GraphicKind::None || (scalar.kind != GraphicKind::None && scalar.kind != kind))
                    throw std::invalid_argument("Invalid graphical type for runtime parameter '" + parameterName + "'");
                ScalarView view;
                view.kind = ScalarKind::Object;
                view.object = nullptr;
                if (scalar.object) {
                    try {
                        graphics.push_back(RuntimeGraphicData::create(kind, scalar));
                    } catch (const std::invalid_argument& error) {
                        throw std::invalid_argument("Invalid runtime parameter '" + parameterName + "': " + error.what());
                    }
                    view.object = graphics.back().view();
                }
                return view;
            } else {
                return scalarViewOf(scalar);
            }
        }, value)});
        names.push_back(&name);
    }
    std::size_t failed = 0;
    const auto status = writeRuntimeParameters_(updates.data(), updates.size(), &failed);
    if (status == RuntimeParameterStatus::Success) return;
    const auto name = failed < names.size() ? *names[failed] : std::string("<unknown>");
    if (status == RuntimeParameterStatus::InvalidValue)
        throw std::invalid_argument("Invalid type or range for runtime parameter '" + name + "'");
    throw std::runtime_error("Cannot update runtime parameter '" + name + "'");
}

CompiledModel::~CompiledModel() { library_.unload(); }

} // namespace lpy::cpp::detail
