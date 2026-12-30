#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <random>
#include <mutex>
#include <algorithm>

namespace {
constexpr int C = 16;
constexpr int E = 32;
constexpr int H = 128;
constexpr int V = 512;
constexpr int I = C * E;

struct Model {
    float emb[V][E];
    float w1[H][I];
    float b1[H];
    float w2[V][H];
    float b2[V];
};

struct Header {
    char magic[8];
    uint32_t version;
    uint32_t payload_size;
};

Model model{};
bool initialized = false;
std::mutex model_mutex;
std::mt19937 rng(12345);

bool valid_token(uint16_t token) {
    return token < V;
}

bool forward(
    const uint16_t* ctx,
    float* x,
    float* h,
    float* p
) {
    for (int c = 0; c < C; ++c) {
        if (!valid_token(ctx[c]))
            return false;

        std::memcpy(
            x + c * E,
            model.emb[ctx[c]],
            E * sizeof(float)
        );
    }

    for (int j = 0; j < H; ++j) {
        float sum = model.b1[j];

        for (int i = 0; i < I; ++i)
            sum += model.w1[j][i] * x[i];

        if (!std::isfinite(sum))
            return false;

        h[j] = std::tanh(sum);
    }

    float maximum = -1e30f;

    for (int k = 0; k < V; ++k) {
        float sum = model.b2[k];

        for (int j = 0; j < H; ++j)
            sum += model.w2[k][j] * h[j];

        if (!std::isfinite(sum))
            return false;

        p[k] = sum;
        maximum = std::max(maximum, sum);
    }

    double total = 0.0;

    for (int k = 0; k < V; ++k) {
        p[k] = std::exp(p[k] - maximum);

        if (!std::isfinite(p[k]))
            return false;

        total += p[k];
    }

    if (!std::isfinite(total) || total <= 0.0)
        return false;

    for (int k = 0; k < V; ++k) {
        p[k] = static_cast<float>(p[k] / total);

        if (!std::isfinite(p[k]))
            return false;
    }

    return true;
}
}

extern "C" {

int gemind_neural_v3_init() {
    std::lock_guard<std::mutex> lock(model_mutex);

    std::memset(&model, 0, sizeof(model));

    std::uniform_real_distribution<float> emb_dist(-0.1f, 0.1f);

    const float w1_limit = std::sqrt(
        6.0f / static_cast<float>(I + H)
    );

    const float w2_limit = std::sqrt(
        6.0f / static_cast<float>(H + V)
    );

    std::uniform_real_distribution<float> w1_dist(
        -w1_limit, w1_limit
    );

    std::uniform_real_distribution<float> w2_dist(
        -w2_limit, w2_limit
    );

    for (int k = 0; k < V; ++k) {
        for (int e = 0; e < E; ++e)
            model.emb[k][e] = emb_dist(rng);
    }

    for (int j = 0; j < H; ++j) {
        for (int i = 0; i < I; ++i)
            model.w1[j][i] = w1_dist(rng);
    }

    for (int k = 0; k < V; ++k) {
        for (int j = 0; j < H; ++j)
            model.w2[k][j] = w2_dist(rng);
    }

    initialized = true;
    return 1;
}


float gemind_neural_v3_train(
    const uint16_t* data,
    int n,
    int steps,
    float lr
) {
    if (!data || n <= C || steps <= 0 ||
        !std::isfinite(lr) || lr <= 0.0f || lr > 1.0f)
        return -1.0f;

    std::lock_guard<std::mutex> lock(model_mutex);

    if (!initialized)
        return -1.0f;

    float x[I], h[H], p[V];
    float dh[H], dx[I];

    double total_loss = 0.0;

    for (int s = 0; s < steps; ++s) {
        int pos = C + static_cast<int>(rng() % (n - C));

        uint16_t ctx[C];

        for (int c = 0; c < C; ++c)
            ctx[c] = data[pos - C + c];

        int target = data[pos];

        if (!valid_token(static_cast<uint16_t>(target)))
            return -1.0f;

        if (!forward(ctx, x, h, p))
            return -1.0f;

        total_loss -= std::log(std::max(p[target], 1e-12f));

        // Softmax + cross entropy.
        p[target] -= 1.0f;

        std::memset(dh, 0, sizeof(dh));
        std::memset(dx, 0, sizeof(dx));

        // Gradien hidden memakai bobot output lama.
        for (int k = 0; k < V; ++k) {
            for (int j = 0; j < H; ++j)
                dh[j] += model.w2[k][j] * p[k];
        }

        // Gradien input memakai bobot hidden lama.
        for (int j = 0; j < H; ++j) {
            float g = dh[j] * (1.0f - h[j] * h[j]);

            for (int i = 0; i < I; ++i)
                dx[i] += model.w1[j][i] * g;
        }

        // Update output.
        for (int k = 0; k < V; ++k) {
            for (int j = 0; j < H; ++j)
                model.w2[k][j] -= lr * p[k] * h[j];

            model.b2[k] -= lr * p[k];
        }

        // Update hidden.
        for (int j = 0; j < H; ++j) {
            float g = dh[j] * (1.0f - h[j] * h[j]);

            for (int i = 0; i < I; ++i)
                model.w1[j][i] -= lr * g * x[i];

            model.b1[j] -= lr * g;
        }

        // Update embedding.
        for (int c = 0; c < C; ++c) {
            int token = ctx[c];

            for (int e = 0; e < E; ++e)
                model.emb[token][e] -= lr * dx[c * E + e];
        }
    }

    return static_cast<float>(total_loss / steps);
}


int gemind_neural_v3_predict(
    const uint16_t* ctx,
    float* out_probs
) {
    if (!ctx || !out_probs)
        return 0;

    std::lock_guard<std::mutex> lock(model_mutex);

    if (!initialized)
        return 0;

    float x[I], h[H], p[V];

    if (!forward(ctx, x, h, p))
        return 0;

    std::memcpy(out_probs, p, sizeof(p));
    return 1;
}


int gemind_neural_v3_evaluate(
    const uint16_t* data,
    int n,
    int start,
    int max_samples,
    float* out_loss,
    float* out_accuracy,
    int* out_samples
) {
    if (!data || !out_loss || !out_accuracy || !out_samples ||
        n <= C || start < C || start >= n ||
        max_samples <= 0 || max_samples > 100000)
        return 0;

    std::lock_guard<std::mutex> lock(model_mutex);

    if (!initialized)
        return 0;

    int available = n - start;
    int samples = std::min(available, max_samples);

    if (samples <= 0)
        return 0;

    float x[I], h[H], p[V];

    double total_loss = 0.0;
    int correct = 0;

    for (int i = 0; i < samples; ++i) {
        int pos = start + static_cast<int>(
            (static_cast<long long>(i) * available) / samples
        );

        uint16_t ctx[C];

        for (int c = 0; c < C; ++c)
            ctx[c] = data[pos - C + c];

        int target = data[pos];

        if (!valid_token(static_cast<uint16_t>(target)) ||
            !forward(ctx, x, h, p))
            return 0;

        int predicted = 0;

        for (int k = 1; k < V; ++k) {
            if (p[k] > p[predicted])
                predicted = k;
        }

        total_loss -= std::log(std::max(p[target], 1e-12f));

        if (predicted == target)
            ++correct;
    }

    *out_loss = static_cast<float>(total_loss / samples);
    *out_accuracy = static_cast<float>(correct) / samples;
    *out_samples = samples;

    return 1;
}


int gemind_neural_v3_generate(
    const uint16_t* prefix,
    int prefix_len,
    uint16_t* output,
    int max_len,
    float temperature
) {
    if ((!prefix && prefix_len > 0) ||
        !output || max_len <= 0 || max_len > 100000 ||
        !std::isfinite(temperature) ||
        temperature < 0.05f || temperature > 5.0f)
        return -1;

    std::lock_guard<std::mutex> lock(model_mutex);

    if (!initialized)
        return -1;

    uint16_t ctx[C];
    std::fill(ctx, ctx + C, static_cast<uint16_t>(0));

    for (int i = 0; i < prefix_len; ++i) {
        if (!valid_token(prefix[i]))
            return -1;

        std::memmove(ctx, ctx + 1, (C - 1) * sizeof(uint16_t));
        ctx[C - 1] = prefix[i];
    }

    float x[I], h[H], p[V];
    int length = 0;

    while (length < max_len) {
        if (!forward(ctx, x, h, p))
            return length > 0 ? length : -1;

        double total = 0.0;

        for (int k = 0; k < V; ++k) {
            p[k] = std::pow(
                std::max(p[k], 1e-12f),
                1.0f / temperature
            );

            total += p[k];
        }

        if (!std::isfinite(total) || total <= 0.0)
            break;

        std::uniform_real_distribution<float> dist(
            0.0f, static_cast<float>(total)
        );

        float r = dist(rng);
        int selected = 0;

        while (selected < V - 1 && (r -= p[selected]) > 0.0f)
            ++selected;

        output[length++] = static_cast<uint16_t>(selected);

        std::memmove(ctx, ctx + 1, (C - 1) * sizeof(uint16_t));
        ctx[C - 1] = static_cast<uint16_t>(selected);
    }

    return length;
}


int gemind_neural_v3_save(const char* path) {
    if (!path || !*path)
        return 0;

    std::lock_guard<std::mutex> lock(model_mutex);

    if (!initialized)
        return 0;

    FILE* f = std::fopen(path, "wb");

    if (!f)
        return 0;

    Header header{};
    std::memcpy(header.magic, "GEMIND3", 7);
    header.version = 3;
    header.payload_size = sizeof(Model);

    bool ok =
        std::fwrite(&header, sizeof(header), 1, f) == 1 &&
        std::fwrite(&model, sizeof(model), 1, f) == 1;

    return std::fclose(f) == 0 && ok;
}


int gemind_neural_v3_load(const char* path) {
    if (!path || !*path)
        return 0;

    std::lock_guard<std::mutex> lock(model_mutex);

    FILE* f = std::fopen(path, "rb");

    if (!f)
        return 0;

    Header header{};
    Model temporary{};

    bool ok = std::fread(&header, sizeof(header), 1, f) == 1;

    if (ok) {
        ok =
            std::memcmp(header.magic, "GEMIND3", 7) == 0 &&
            header.version == 3 &&
            header.payload_size == sizeof(Model);
    }

    if (ok)
        ok = std::fread(&temporary, sizeof(temporary), 1, f) == 1;

    std::fclose(f);

    if (!ok)
        return 0;

    model = temporary;
    initialized = true;

    return 1;
}


int gemind_neural_v3_ready() {
    std::lock_guard<std::mutex> lock(model_mutex);
    return initialized ? 1 : 0;
}

}
