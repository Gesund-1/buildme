#ifndef NANOMIND_CLI_COMMANDS_H
#define NANOMIND_CLI_COMMANDS_H

#include "generation.h"

#include <cstddef>
#include <string>

namespace nm {
namespace cli {

void print_help();

void print_settings(const GenerationOptions& options);

bool handle_setting_command(
    const std::string& command,
    GenerationOptions& options,
    size_t vocab_size
);

}
}

#endif
