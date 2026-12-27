#include "optimizer.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace nm;
using namespace nm::autograd;

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        // Test 1: Adam updates parameter.
        Variable x(Tensor({1}, 3.0f));
        std::vector<Variable*> parameters = {&x};

        Adam optimizer(0.1f);

        Variable loss = mean(multiply(x, x));
        loss.backward();

        float initial_loss = loss.data().at(0);
        float initial_value = x.data().at(0);

        optimizer.step(parameters);

        require(
            x.data().at(0) < initial_value,
            "Adam failed to decrease parameter"
        );

        require(optimizer.steps() == 1, "Adam step counter failed");

        // Test 2: Repeated optimization converges.
        for (int i = 0; i < 300; ++i) {
            optimizer.zero_grad(parameters);

            Variable current_loss = mean(multiply(x, x));
            current_loss.backward();

            optimizer.step(parameters);
        }

        require(
            std::fabs(x.data().at(0)) < 0.1f,
            "Adam failed to converge"
        );

        require(
            optimizer.steps() == 301,
            "Adam repeated step counter failed"
        );

        // Test 3: Weight decay.
        Variable w(Tensor({1}, 2.0f));
        std::vector<Variable*> weight_parameters = {&w};

        Adam decay_optimizer(0.01f, 0.9f, 0.999f, 1e-8f, 0.1f);

        Variable zero_loss = mean(multiply(w, Variable(
            Tensor({1}, 0.0f), false
        )));

        zero_loss.backward();
        decay_optimizer.step(weight_parameters);

        require(
            w.data().at(0) < 2.0f,
            "Adam weight decay failed"
        );

        // Test 4: Invalid learning rate.
        bool rejected = false;

        try {
            Adam invalid(0.0f);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }

        require(rejected, "Adam accepted invalid learning rate");

        // Test 5: Null parameter.
        rejected = false;

        try {
            Adam null_optimizer;
            null_optimizer.step({nullptr});
        } catch (const std::invalid_argument&) {
            rejected = true;
        }

        require(rejected, "Adam accepted null parameter");

        std::cout << "Initial loss: " << initial_loss << '\n';
        std::cout << "Final parameter: " << x.data().at(0) << '\n';
        std::cout << "Adam steps: " << optimizer.steps() << '\n';
        std::cout << "All Adam tests passed.\n";

        return 0;
    } catch (const std::exception& error) {
        std::cerr << "TEST FAILED: " << error.what() << '\n';
        return 1;
    }
}
