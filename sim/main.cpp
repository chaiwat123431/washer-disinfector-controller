#include "Simulation.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

void printUsage(std::FILE* out) {
    std::fprintf(out,
                 "Usage: simulator [--program <name>] [--fault <name>]\n"
                 "                 [--speed <factor|max>] [--help]\n"
                 "\n"
                 "Runs one washer-disinfector cycle on a simulated machine.\n"
                 "Logs go to stderr, the JSON cycle record to stdout.\n"
                 "\n"
                 "  --program <name> standard (default) or demo, a short cycle for\n"
                 "                   demonstration only, not a real disinfection cycle\n"
                 "  --fault <name>   inject one fault during the cycle\n"
                 "  --speed <value>  simulated seconds per real second (default 1),\n"
                 "                   or max to run without waiting\n"
                 "  --help           show this text\n"
                 "\n"
                 "Faults:\n%s"
                 "\n"
                 "Exit code: 0 PASS, 1 FAIL, 2 wrong arguments.\n",
                 wdc::sim::faultOptionNames().c_str());
}

bool parseSpeed(const std::string& text, wdc::sim::SimOptions& options) {
    if (text == "max") {
        options.maxSpeed = true;
        return true;
    }
    char* end = nullptr;
    const double speed = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' || !std::isfinite(speed) || speed <= 0.0) {
        return false;
    }
    options.speed = speed;
    return true;
}

int usageError(const char* message, const std::string& value) {
    std::fprintf(stderr, "error: %s%s\n\n", message, value.c_str());
    printUsage(stderr);
    return wdc::sim::kExitUsage;
}

}  // namespace

int main(int argc, char** argv) {
    wdc::sim::SimOptions options;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (arg == "--help" || arg == "-h") {
            printUsage(stdout);
            return wdc::sim::kExitPass;
        }
        if (arg == "--fault" && hasValue) {
            const std::string name = argv[++i];
            if (!wdc::sim::parseFaultName(name, options.fault)) {
                return usageError("unknown fault: ", name);
            }
            continue;
        }
        if (arg == "--program" && hasValue) {
            const std::string name = argv[++i];
            if (name != "standard" && name != "demo") {
                return usageError("unknown program: ", name);
            }
            options.demoProgram = name == "demo";
            continue;
        }
        if (arg == "--speed" && hasValue) {
            const std::string value = argv[++i];
            if (!parseSpeed(value, options)) {
                return usageError("invalid speed: ", value);
            }
            continue;
        }
        return usageError("unknown or incomplete argument: ", arg);
    }

    return wdc::sim::runSimulation(options);
}
