#include "llama_importer.h"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    if (argc != 4) {
        std::cerr
            << "Usage:\n"
            << "  gemind_import <config.json> <model.safetensors> <output.nm>\n";
        return 1;
    }

    std::string error;

    std::cout << "GeMind Native Llama Importer\n";
    std::cout << "Reading configuration and Safetensors...\n";

    if (!nm::LlamaImporter::import_safetensors(
            argv[1],
            argv[2],
            argv[3],
            &error)) {
        std::cerr << "Import failed: " << error << '\n';
        return 1;
    }

    std::cout << "Import completed and output model validated.\n";
    std::cout << "Output: " << argv[3] << '\n';

    return 0;
}
