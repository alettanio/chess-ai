/*
 * BppHeaderTool: reads reflection markers and writes registration code (Unreal Header Tool equivalent).
 *
 *   BppHeaderTool [--root dir] --module App src/App Engine/Content --out build/gen/App.generated.cpp
 *                 [--scripts] [--unlisted] [--manifest build/Reflection.json] [--check]
 *
 * --module may be repeated; the options after it belong to that module.
 * --scripts adds CreateScripts() for classes derived from BppScript.
 * --check   parses and validates without writing files.
 */
#include "HeaderTool/Model.hpp"
#include "Common/Files.hpp"
#include <chrono>
#include <iostream>
#include <map>
#include <set>

namespace {
struct Job {
    uht::Module module;
    std::vector<std::string> folders;
    std::string output;
    bool scripts = false;
};
int Usage() {
    std::cout << "Usage: BppHeaderTool [--root dir] --module Name folder... --out file.cpp [--scripts] [--unlisted] [--manifest file.json] [--check]\n";
    return 2;
}
}

int main() try {
    const auto given = tool::Arguments();
    const auto started = std::chrono::steady_clock::now();
    std::vector<Job> jobs;
    std::string manifest;
    bool check = false;
    for (size_t i = 0; i < given.size(); ++i) {
        const auto& option = given[i];
        auto value = [&]() -> std::string {
            if (++i >= given.size()) throw std::runtime_error(option + " needs a value");
            return given[i];
        };
        if (option == "--help" || option == "-h") { Usage(); return 0; }
        else if (option == "--root") tool::fs::current_path(value());
        else if (option == "--manifest") manifest = value();
        else if (option == "--check") check = true;
        else if (option == "--module") { jobs.emplace_back(); jobs.back().module.name = value(); }
        else if (jobs.empty()) { std::cerr << "error: " << option << " must follow --module\n"; return Usage(); }
        else if (option == "--out") jobs.back().output = value();
        else if (option == "--scripts") jobs.back().scripts = true;
        else if (option == "--unlisted") jobs.back().module.unlisted = true;
        else if (option.rfind("--", 0) == 0) { std::cerr << "error: unknown option " << option << "\n"; return Usage(); }
        else jobs.back().folders.push_back(option);
    }
    if (jobs.empty()) return Usage();

    uht::Diagnostics diagnostics;
    size_t scanned = 0, functions = 0, properties = 0, classes = 0, enums = 0;
    std::map<std::string, std::string> owners;
    for (auto& job : jobs) {
        std::set<std::string> seen;
        for (const auto& folder : job.folders) {
            if (!tool::fs::is_directory(folder)) throw std::runtime_error("Missing folder " + folder);
            for (const auto& path : tool::ListFiles(folder, {".hpp", ".h"})) {
                const auto file = tool::Slashes(path);
                if (!seen.insert(file).second) continue;
                std::string source;
                if (!tool::ReadText(path, source)) throw std::runtime_error("Cannot read " + file);
                ++scanned;
                if (uht::ParseHeader(file, source, job.module, diagnostics)) job.module.headers.push_back(file);
            }
        }
    }
    std::vector<const uht::Module*> all;
    for (const auto& job : jobs) all.push_back(&job.module);
    for (auto& job : jobs) {
        uht::Validate(job.module, all, diagnostics);
        for (const auto& info : job.module.classes) {
            ++classes;
            functions += info.functions.size();
            properties += info.properties.size();
            // Tests are programs of their own, so their names never meet those of a game.
            if (job.module.unlisted) continue;
            if (auto [it, added] = owners.emplace(info.name, job.module.name); !added && it->second != job.module.name)
                diagnostics.Error(info.file, info.line, "Class " + info.name + " is already reflected by module " + it->second);
        }
        enums += job.module.enums.size();
        if (job.output.empty() && !check) throw std::runtime_error("Module " + job.module.name + " has no --out file");
    }
    for (const auto& text : diagnostics.warnings) std::cerr << text << "\n";
    for (const auto& text : diagnostics.errors) std::cerr << text << "\n";
    if (!diagnostics.errors.empty()) {
        std::cerr << "BppHeaderTool: " << diagnostics.errors.size() << " error(s)\n";
        return 1;
    }
    size_t written = 0;
    if (!check) {
        std::vector<uht::Module> modules;
        for (auto& job : jobs) {
            written += tool::WriteIfChanged(job.output, uht::GenerateSource(job.module, all, job.output, job.scripts));
            modules.push_back(job.module);
        }
        if (!manifest.empty()) written += tool::WriteIfChanged(manifest, uht::GenerateManifest(modules));
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    std::cout << "BppHeaderTool: " << scanned << " headers, " << classes << " classes, " << functions << " functions, "
              << properties << " properties, " << enums << " enums, " << written << " files updated (" << elapsed << " ms)\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << (std::string(error.what()).find("): error:") == std::string::npos ? "BppHeaderTool: error: " : "") << error.what() << "\n";
    return 1;
}
