# ONNX Runtime with DirectML

Not in the repo. From the NuGet packages Microsoft.ML.OnnxRuntime.DirectML 1.24.4 and Microsoft.AI.DirectML 1.15.4:

- `windows-x64/include/onnxruntime/core/session/`: `build/native/include/*.h`, except
- `windows-x64/include/onnxruntime/core/providers/dml/dml_provider_factory.h`
- `windows-x64/lib/`: `runtimes/win-x64/native/onnxruntime.lib` and `.dll`, and `bin/x64-win/DirectML.dll`

Programs need `onnxruntime.dll`, `DirectML.dll` and the Visual C++ 2022 runtime next to them.
