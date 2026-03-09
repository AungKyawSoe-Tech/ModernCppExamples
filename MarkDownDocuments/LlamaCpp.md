# LLAMA.CPP AND C++ FOR DEEP LEARNING INFERENCE

## Overview

`llama.cpp` is a high-performance C/C++ inference engine for running large language models (LLMs) locally.
It focuses on efficient CPU and GPU inference using quantized `GGUF` models.

This chapter shows how to integrate `llama.cpp` into modern C++ projects using two practical approaches:

1. **HTTP server mode** (easiest to integrate in existing C++ services)
2. **Direct C API mode** (lowest latency and full control)

## Why `llama.cpp` for C++ Projects?

### Advantages
- ✅ **Local inference** with no cloud dependency
- ✅ **C/C++ native runtime** with minimal overhead
- ✅ **Quantization support** (`Q4`, `Q5`, `Q8`, etc.) for lower RAM usage
- ✅ **Cross-platform** support (Linux, Windows, macOS)
- ✅ **Edge-friendly** for embedded and on-prem deployments

### Typical Use Cases
- Local copilots and coding assistants
- Private enterprise chatbots (data never leaves your machine/network)
- Offline document Q&A with Retrieval-Augmented Generation (RAG)
- On-device AI assistants for robotics/industrial systems

## Installation (Linux)

```bash
# 1) Clone llama.cpp
git clone https://github.com/ggerganov/llama.cpp.git
cd llama.cpp

# 2) Build (CPU)
cmake -S . -B build
cmake --build build -j$(nproc)

# 3) Optional: run server mode
./build/bin/llama-server -m /path/to/model.gguf -c 4096 -ngl 0
```

Notes:
- `-m` points to a local `GGUF` model file.
- `-c` sets context size (`n_ctx`).
- `-ngl` controls GPU layers (`0` means CPU-only).

## Approach 1: C++ Client to `llama-server` (Recommended First)

This is the fastest way to add LLM features to an existing C++ backend.
Your C++ app sends prompts to `llama-server` over HTTP.

### Minimal Request Flow

```cpp
// Pseudocode flow
// 1) Build JSON payload with model prompt and generation parameters
// 2) POST to http://127.0.0.1:8080/completion
// 3) Parse JSON response
// 4) Use generated text in your application
```

### Example Payload

```json
{
  "prompt": "Explain RAII in modern C++ in 5 bullet points.",
  "n_predict": 128,
  "temperature": 0.2,
  "top_p": 0.9,
  "stop": ["</s>"]
}
```

### C++ (libcurl + nlohmann/json) Example

```cpp
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <iostream>
#include <string>

using json = nlohmann::json;

static size_t write_callback(void* contents, size_t size, size_t nmemb, void* userp) {
    auto* out = static_cast<std::string*>(userp);
    out->append(static_cast<char*>(contents), size * nmemb);
    return size * nmemb;
}

int main() {
    CURL* curl = curl_easy_init();
    if (!curl) {
        std::cerr << "Failed to initialize curl\n";
        return 1;
    }

    const std::string url = "http://127.0.0.1:8080/completion";
    json payload = {
        {"prompt", "Summarize move semantics in C++20."},
        {"n_predict", 128},
        {"temperature", 0.2},
        {"top_p", 0.9}
    };

    std::string response;
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.dump().c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

    const CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        std::cerr << "Request failed: " << curl_easy_strerror(rc) << "\n";
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        return 1;
    }

    try {
        const auto parsed = json::parse(response);
        std::cout << parsed.value("content", "") << "\n";
    } catch (const std::exception& ex) {
        std::cerr << "JSON parse error: " << ex.what() << "\n";
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return 0;
}
```

## Approach 2: Direct `llama.cpp` C API (Advanced)

Direct API integration gives full control over model lifecycle, KV cache, batching, and token streaming.
Use this when you need lower latency, tighter memory control, or custom scheduling.

### Typical Lifecycle

1. Call `llama_backend_init()` once at startup
2. Load model with `llama_model_load_from_file(...)`
3. Create context with `llama_init_from_model(...)`
4. Tokenize prompt
5. Run decode loop and sample next token
6. Free context/model and shutdown backend

### Skeleton Example (API names may evolve)

```cpp
#include "llama.h"

int main() {
    llama_backend_init();

    llama_model_params mparams = llama_model_default_params();
    llama_model* model = llama_model_load_from_file("/path/to/model.gguf", mparams);
    if (!model) return 1;

    llama_context_params cparams = llama_context_default_params();
    cparams.n_ctx = 4096;

    llama_context* ctx = llama_init_from_model(model, cparams);
    if (!ctx) {
        llama_model_free(model);
        return 1;
    }

    // Tokenize + decode loop + sampling would go here.

    llama_free(ctx);
    llama_model_free(model);
    llama_backend_free();
    return 0;
}
```

## Performance Tuning Checklist

- Set `n_threads` close to physical CPU cores
- Use quantized models (`Q4_K_M`, `Q5_K_M`, `Q8_0`) for memory/speed balance
- Tune `n_ctx` carefully: larger context means higher memory and slower decode
- For GPU offload, increase `-ngl` until VRAM limit is reached
- Reuse context/session when possible to avoid repeated warm-up
- Stream tokens for better UX in chat applications

## Safety and Production Considerations

- Validate and sanitize user prompts before logging or persistence
- Add request timeouts and cancellation in your C++ service layer
- Cap max tokens per request to avoid runaway latency/cost
- Monitor latency (`prefill` vs `decode`) and memory usage
- Use model version pinning for deterministic deployments

## RAG Integration Pattern

For domain-specific answers, combine `llama.cpp` with vector retrieval:

1. Chunk documents
2. Generate embeddings
3. Store vectors in a DB/index (FAISS, Qdrant, etc.)
4. Retrieve top-k chunks per query
5. Build augmented prompt and send to `llama.cpp`

This keeps responses grounded in your project documentation and codebase.

## Build Integration (CMake)

If you use server mode only, your C++ app can stay dependency-light and just link HTTP/JSON libs.
For direct C API mode, add `llama.cpp` include/library paths explicitly:

```cmake
# Example only: adjust paths for your environment
target_include_directories(MyApp PRIVATE /path/to/llama.cpp/include)
target_link_libraries(MyApp PRIVATE llama)
```

## Common Pitfalls

- Loading an incompatible model format (use `GGUF`)
- Mismatch between context size and model memory requirements
- Forgetting to set thread count for target hardware
- Treating server-mode JSON schema as fixed across versions
- Not budgeting for token generation latency under concurrency

## Summary

`llama.cpp` makes local deep learning inference practical in C++ systems.
Start with server mode for quick integration, then move to direct C API when you need tighter control and maximum performance.
