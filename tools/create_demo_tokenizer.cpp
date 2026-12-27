#include "tokenizer.h"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    if (argc > 2) {
        std::cerr << "Usage: create_demo_tokenizer [output-file]\n";
        return 1;
    }

    const std::string output =
        argc == 2 ? argv[1] : "demo-tokenizer.nmv";

    nm::Tokenizer tokenizer;

    tokenizer.add_special_token("<|user|>");
    tokenizer.add_special_token("<|assistant|>");

    tokenizer.add_token("\n");
    tokenizer.add_token("hi");
    tokenizer.add_token("hello");
    tokenizer.add_token("ok");
    tokenizer.add_token("thanks");

    tokenizer.add_special_token("<eos>");
    tokenizer.set_eos_token("<eos>");

    if (tokenizer.vocab_size() != 8) {
        std::cerr << "Unexpected vocabulary size: "
                  << tokenizer.vocab_size() << '\n';
        return 1;
    }

    if (!tokenizer.save(output)) {
        std::cerr << "Failed to save tokenizer: "
                  << output << '\n';
        return 1;
    }

    std::cout << "Demo tokenizer created: " << output << '\n';
    std::cout << "Vocabulary size: "
              << tokenizer.vocab_size() << '\n';

    return 0;
}
