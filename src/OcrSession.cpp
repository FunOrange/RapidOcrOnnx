#ifdef __DIRECTML__
#define NOMINMAX
#include <windows.h>
#include <onnxruntime/core/providers/dml/dml_provider_factory.h>
#endif
#include "OcrSession.h"
#include "OcrUtils.h"

static std::unique_ptr<Ort::Session>
createSession(Ort::Env &env, const std::string &path, const Ort::SessionOptions &options) {
#ifdef _WIN32
    return std::unique_ptr<Ort::Session>(new Ort::Session(env, strToWstr(path).c_str(), options));
#else
    return std::unique_ptr<Ort::Session>(new Ort::Session(env, path.c_str(), options));
#endif
}

#ifdef __DIRECTML__
// ONNX Runtime loads these when it first needs them, and a missing one ends the process instead of throwing.
static void checkDirectMLLoads() {
    for (const char *dll: {"dxgi.dll", "d3d12.dll", "DirectML.dll"}) {
        if (!LoadLibraryA(dll)) {
            throw std::runtime_error(std::string("can't load ") + dll + ", error " + std::to_string(GetLastError()));
        }
    }
}

static Ort::SessionOptions createGpuOptions() {
    Ort::SessionOptions options;
    options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
    // both required by DirectML
    options.DisableMemPattern();
    options.SetExecutionMode(ORT_SEQUENTIAL);
    // the CPU has next to nothing to do; by default, each session would start a thread per core
    options.SetIntraOpNumThreads(1);
    // the fastest GPU, whichever index it has: on laptops, GPU 0 is often the slower integrated one
    const OrtDmlApi *dml = nullptr;
    Ort::ThrowOnError(Ort::GetApi().GetExecutionProviderApi("DML", ORT_API_VERSION,
                                                            reinterpret_cast<const void **>(&dml)));
    OrtDmlDeviceOptions device{OrtDmlPerformancePreference::HighPerformance, OrtDmlDeviceFilter::Gpu};
    Ort::ThrowOnError(dml->SessionOptionsAppendExecutionProvider_DML2(options, &device));
    return options;
}
#endif

void OcrSession::init(const std::string &modelPath, const Ort::SessionOptions &options, bool gpu, size_t maxSessions,
                      const std::shared_ptr<OcrGpu> &device) {
    path = modelPath;
    maxGpuSessions = maxSessions;
    gpuDevice = device;
    Ort::SessionOptions sessionOptions = options.Clone();
    if (!gpu) {
        // The arena keeps the most memory any run needed, plus more for each new input size: hundreds of MB.
        // Without it, that memory is freed after each run, and runs take about 10% longer.
        // Memory patterns must stay on: with both off, runs take about 40% longer.
        sessionOptions.DisableCpuMemArena();
    }
    anySize = createSession(env, path, sessionOptions);
    Ort::AllocatorWithDefaultOptions allocator;
    inputName = anySize->GetInputNameAllocated(0, allocator).get();
    outputName = anySize->GetOutputNameAllocated(0, allocator).get();
#ifdef __DIRECTML__
    useGpu = gpu;
    if (!useGpu) return;
    checkDirectMLLoads();
    for (const char *name: anySize->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetSymbolicDimensions()) {
        openDimensions.emplace_back(name);
    }
    anySize.reset(); // only needed for the names
#endif
}

Ort::Session &OcrSession::sessionFor(const InputShape &shape) {
#ifdef __DIRECTML__
    if (useGpu) {
        for (auto it = gpuSessions.begin(); it != gpuSessions.end(); ++it) {
            if (it->shape == shape) {
                gpuSessions.splice(gpuSessions.begin(), gpuSessions, it);
                return *gpuSessions.front().session;
            }
        }

        if (!gpuDevice->options) {
            gpuDevice->options.reset(new Ort::SessionOptions(createGpuOptions()));
        }
        Ort::SessionOptions options = gpuDevice->options->Clone();
        for (size_t i = 0; i < openDimensions.size(); ++i) {
            if (!openDimensions[i].empty()) {
                options.AddFreeDimensionOverrideByName(openDimensions[i].c_str(), shape[i]);
            }
        }

        if (gpuSessions.size() >= maxGpuSessions) {
            gpuSessions.pop_back(); // first, to free its memory
        }
        auto session = createSession(env, path, options);
        gpuSessions.push_front(Sized{shape, std::move(session)});
        return *gpuSessions.front().session;
    }
#endif
    return *anySize;
}

std::vector<Ort::Value> OcrSession::run(std::vector<float> &values, const InputShape &shape) {
    auto memoryInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
    Ort::Value input = Ort::Value::CreateTensor<float>(memoryInfo, values.data(), values.size(),
                                                       shape.data(), shape.size());
    const char *inputNames[] = {inputName.c_str()};
    const char *outputNames[] = {outputName.c_str()};
    return sessionFor(shape).Run(Ort::RunOptions{nullptr}, inputNames, &input, 1, outputNames, 1);
}
