// ===================================================================
// LLAMA.CPP SERVER INTEGRATION EXAMPLE (C++)
// ===================================================================
// This example demonstrates how to call a local llama.cpp server from C++.
//
// Modes:
// 1) Dry run (default): build and print request payload only
// 2) Send mode: POST payload to /completion endpoint
//
// Build behavior:
// - If both libcurl and nlohmann/json are available, HTTP mode is enabled.
// - Otherwise, this example still compiles and prints setup instructions.
//
// Typical usage:
//   ./LlamaCppExample
//   ./LlamaCppExample --prompt "Explain RAII in C++" --send
//   ./LlamaCppExample --url http://127.0.0.1:8080/completion --send
// ===================================================================

#include <iostream>
#include <string>
#include <vector>

#if defined(LLAMA_EXAMPLE_ENABLE_HTTP)
#include <curl/curl.h>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace {

struct Options {
    std::string url = "http://127.0.0.1:8080/completion";
    std::string prompt = "Explain move semantics in modern C++ in 5 bullet points.";
    int n_predict = 128;
    double temperature = 0.2;
    double top_p = 0.9;
    bool send_request = false;
};

void print_usage(const char* program_name) {
    std::cout
        << "Usage: " << program_name << " [options]\n\n"
        << "Options:\n"
        << "  --url <value>          llama-server completion URL\n"
        << "                         (default: http://127.0.0.1:8080/completion)\n"
        << "  --prompt <value>       Prompt text\n"
        << "  --n-predict <value>    Max generated tokens (default: 128)\n"
        << "  --temperature <value>  Sampling temperature (default: 0.2)\n"
        << "  --top-p <value>        Nucleus sampling top-p (default: 0.9)\n"
        << "  --send                 Send HTTP request to server\n"
        << "  --help                 Show this help\n\n"
        << "Default mode is dry-run (no network call).\n";
}

bool get_value_arg(int argc, char** argv, int& i, std::string& out) {
    if (i + 1 >= argc) {
        return false;
    }
    ++i;
    out = argv[i];
    return true;
}

bool parse_int(const std::string& s, int& out) {
    try {
        size_t consumed = 0;
        const int value = std::stoi(s, &consumed);
        if (consumed != s.size()) {
            return false;
        }
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_double(const std::string& s, double& out) {
    try {
        size_t consumed = 0;
        const double value = std::stod(s, &consumed);
        if (consumed != s.size()) {
            return false;
        }
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_args(int argc, char** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];

        if (arg == "--help") {
            print_usage(argv[0]);
            return false;
        }
        if (arg == "--send") {
            options.send_request = true;
            continue;
        }
        if (arg == "--url") {
            if (!get_value_arg(argc, argv, i, options.url)) {
                std::cerr << "Missing value for --url\n";
                return false;
            }
            continue;
        }
        if (arg == "--prompt") {
            if (!get_value_arg(argc, argv, i, options.prompt)) {
                std::cerr << "Missing value for --prompt\n";
                return false;
            }
            continue;
        }
        if (arg == "--n-predict") {
            std::string value;
            if (!get_value_arg(argc, argv, i, value) || !parse_int(value, options.n_predict)) {
                std::cerr << "Invalid value for --n-predict\n";
                return false;
            }
            continue;
        }
        if (arg == "--temperature") {
            std::string value;
            if (!get_value_arg(argc, argv, i, value) || !parse_double(value, options.temperature)) {
                std::cerr << "Invalid value for --temperature\n";
                return false;
            }
            continue;
        }
        if (arg == "--top-p") {
            std::string value;
            if (!get_value_arg(argc, argv, i, value) || !parse_double(value, options.top_p)) {
                std::cerr << "Invalid value for --top-p\n";
                return false;
            }
            continue;
        }

        std::cerr << "Unknown option: " << arg << "\n";
        return false;
    }

    if (options.n_predict <= 0) {
        std::cerr << "--n-predict must be > 0\n";
        return false;
    }
    if (options.temperature < 0.0) {
        std::cerr << "--temperature must be >= 0\n";
        return false;
    }
    if (options.top_p <= 0.0 || options.top_p > 1.0) {
        std::cerr << "--top-p must be in (0, 1]\n";
        return false;
    }

    return true;
}

size_t write_callback(void* contents, size_t size, size_t nmemb, void* userp) {
    const size_t total_size = size * nmemb;
    auto* output = static_cast<std::string*>(userp);
    output->append(static_cast<char*>(contents), total_size);
    return total_size;
}

std::string extract_text(const json& parsed) {
    if (parsed.contains("content") && parsed["content"].is_string()) {
        return parsed["content"].get<std::string>();
    }

    if (parsed.contains("choices") && parsed["choices"].is_array() && !parsed["choices"].empty()) {
        const auto& first = parsed["choices"][0];
        if (first.contains("text") && first["text"].is_string()) {
            return first["text"].get<std::string>();
        }
        if (first.contains("message") && first["message"].is_object()) {
            const auto& msg = first["message"];
            if (msg.contains("content") && msg["content"].is_string()) {
                return msg["content"].get<std::string>();
            }
        }
    }

    return {};
}

bool post_completion(const Options& options, std::string& generated_text, std::string& raw_response) {
    CURL* curl = curl_easy_init();
    if (curl == nullptr) {
        std::cerr << "Failed to initialize curl\n";
        return false;
    }

    const json payload = {
        {"prompt", options.prompt},
        {"n_predict", options.n_predict},
        {"temperature", options.temperature},
        {"top_p", options.top_p}
    };

    std::string response;
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, options.url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.dump().c_str());
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

    const CURLcode rc = curl_easy_perform(curl);

    long status_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status_code);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (rc != CURLE_OK) {
        std::cerr << "HTTP request failed: " << curl_easy_strerror(rc) << "\n";
        return false;
    }

    if (status_code < 200 || status_code >= 300) {
        std::cerr << "Server returned HTTP status " << status_code << "\n";
        std::cerr << "Response: " << response << "\n";
        return false;
    }

    raw_response = response;

    try {
        const auto parsed = json::parse(response);
        generated_text = extract_text(parsed);
        if (generated_text.empty()) {
            std::cerr << "Response JSON did not contain expected text fields.\n";
            return false;
        }
    } catch (const std::exception& ex) {
        std::cerr << "Failed to parse JSON response: " << ex.what() << "\n";
        return false;
    }

    return true;
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    if (!parse_args(argc, argv, options)) {
        return 1;
    }

    const json payload = {
        {"prompt", options.prompt},
        {"n_predict", options.n_predict},
        {"temperature", options.temperature},
        {"top_p", options.top_p}
    };

    std::cout << "Prepared request payload:\n" << payload.dump(2) << "\n\n";

    if (!options.send_request) {
        std::cout << "Dry-run only. Add --send to call llama-server.\n";
        return 0;
    }

    std::cout << "Sending request to: " << options.url << "\n";

    std::string generated_text;
    std::string raw_response;
    if (!post_completion(options, generated_text, raw_response)) {
        return 1;
    }

    std::cout << "\nGenerated text:\n" << generated_text << "\n";
    std::cout << "\nRaw response:\n" << raw_response << "\n";

    return 0;
}

#else

int main() {
    std::cout << "LlamaCppExample built without HTTP dependencies.\n"
              << "Install both libcurl and nlohmann/json, then reconfigure CMake\n"
              << "to enable live llama-server requests for this example.\n"
              << "\n"
              << "Typical llama-server command:\n"
              << "  ./build/bin/llama-server -m /path/to/model.gguf -c 4096 -ngl 0\n";
    return 0;
}

#endif
