#ifndef __OCR_SESSION_H__
#define __OCR_SESSION_H__

#include <onnxruntime/core/session/onnxruntime_cxx_api.h>
#include <array>
#include <list>
#include <memory>
#include <string>
#include <vector>

typedef std::array<int64_t, 4> InputShape;

// The GPU that the sessions of one OcrLiteImpl run on. Sharing it saves memory: by default, each session gets its own
// DirectML device and command queue. Not shared any wider, so that loading the models again gets a new device.
struct OcrGpu {
    std::unique_ptr<Ort::SessionOptions> options; // created by the first session; copies of it use the same device
};

// A model with one input and one output. On the CPU, it's one session for inputs of any size.
//
// DirectML compiles the model for the size of its input, and does that again on every run if the model
// leaves the size open, which is slower than the CPU. So it gets a session per size, with the size fixed.
// Creating one takes a while: the caller should keep the number of sizes low (see CrnnNet).
class OcrSession {
public:
    // options: for the CPU. useGpu: only has an effect in the DirectML build.
    // maxGpuSessions: how many sizes to keep ready, each of which takes GPU memory.
    void init(const std::string &path, const Ort::SessionOptions &options, bool useGpu, size_t maxGpuSessions,
              const std::shared_ptr<OcrGpu> &gpuDevice);

    std::vector<Ort::Value> run(std::vector<float> &values, const InputShape &shape);

    bool onGpu() const { return useGpu; }

private:
    struct Sized {
        InputShape shape;
        std::unique_ptr<Ort::Session> session;
    };

    Ort::Session &sessionFor(const InputShape &shape);

    Ort::Env env = Ort::Env(ORT_LOGGING_LEVEL_ERROR, "OcrSession");
    std::string path;
    bool useGpu = false;
    size_t maxGpuSessions = 1;
    std::shared_ptr<OcrGpu> gpuDevice;
    std::unique_ptr<Ort::Session> anySize; // the CPU's
    std::list<Sized> gpuSessions;          // last used first
    std::vector<std::string> openDimensions; // names of the input's dimensions, "" for fixed ones
    std::string inputName, outputName;
};

#endif //__OCR_SESSION_H__
