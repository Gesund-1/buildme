#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <random>
#include <mutex>
#include <algorithm>

namespace {
constexpr int C = 32;
constexpr int E = 16;
constexpr int H = 128;
constexpr int V = 256;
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

void forward(
    const unsigned char* ctx,
    float* x,
    float* h,
    float* p
) {
    for (int c = 0; c < C; ++c) {
        std::memcpy(
            x + c * E,
            model.emb[ctx[c]],
            E * sizeof(float)
        );
    }

    for (int j = 0; j < H; ++j) {
        float s = model.b1[j];

        for (int i = 0; i < I; ++i)
            s += model.w1[j][i] * x[i];

        h[j] = std::tanh(s);
    }

    float maximum = -1e30f;

    for (int k = 0; k < V; ++k) {
        float s = model.b2[k];

        for (int j = 0; j < H; ++j)
            s += model.w2[k][j] * h[j];

        p[k] = s;
        maximum = std::max(maximum, s);
    }

    float total = 0;

    for (int k = 0; k < V; ++k) {
        p[k] = std::exp(p[k] - maximum);
        total += p[k];
    }

    if (total <= 0 || !std::isfinite(total))
        return;

    for (int k = 0; k < V; ++k)
        p[k] /= total;
}
}

extern "C" {

int gemind_neural_v2_init() {
    std::lock_guard<std::mutex> lock(model_mutex);

    std::memset(&model, 0, sizeof(model));

    std::uniform_real_distribution<float> dist(-0.5f, 0.5f);

    for (int k = 0; k < V; ++k)
        for (int e = 0; e < E; ++e)
            model.emb[k][e] = dist(rng);

    for (int j = 0; j < H; ++j)
        for (int i = 0; i < I; ++i)
            model.w1[j][i] = dist(rng) * 0.2f;

    for (int k = 0; k < V; ++k)
        for (int j = 0; j < H; ++j)
            model.w2[k][j] = dist(rng) * 0.1f;

    initialized = true;
    return 1;
}


float gemind_neural_v2_train(
    const unsigned char* data,
    int n,
    int steps,
    float lr
) {
    if (!data || n <= 0 || steps <= 0 ||
        !std::isfinite(lr) || lr <= 0 || lr > 1)
        return -1.0f;

    std::lock_guard<std::mutex> lock(model_mutex);

    if (!initialized)
        return -1.0f;

    float x[I], h[H], p[V];
    float dh[H], dx[I];
    float loss = 0.0f;

    for (int s = 0; s < steps; ++s) {
        int pos = static_cast<int>(rng() % n);

        unsigned char ctx[C];

        for (int c = 0; c < C; ++c) {
            int idx = (pos - C + c) % n;
            if (idx < 0) idx += n;
            ctx[c] = data[idx];
        }

        forward(ctx, x, h, p);

        int target = data[pos];

        loss -= std::log(std::max(p[target], 1e-9f));

        // Gradient softmax + cross entropy.
        p[target] -= 1.0f;

        std::memset(dh, 0, sizeof(dh));
        std::memset(dx, 0, sizeof(dx));

        // Tahap 1: hitung gradien hidden memakai bobot lama.
        for (int k = 0; k < V; ++k) {
            for (int j = 0; j < H; ++j) {
                dh[j] += model.w2[k][j] * p[k];
            }
        }

        // Tahap 2: backpropagation ke embedding.
        for (int j = 0; j < H; ++j) {
            float g = dh[j] * (1.0f - h[j] * h[j]);

            for (int i = 0; i < I; ++i) {
                dx[i] += model.w1[j][i] * g;
            }
        }

        // Tahap 3: update output layer.
        for (int k = 0; k < V; ++k) {
            for (int j = 0; j < H; ++j) {
                model.w2[k][j] -= lr * p[k] * h[j];
            }

            model.b2[k] -= lr * p[k];
        }

        // Tahap 4: update hidden layer.
        for (int j = 0; j < H; ++j) {
            float g = dh[j] * (1.0f - h[j] * h[j]);

            for (int i = 0; i < I; ++i) {
                model.w1[j][i] -= lr * g * x[i];
            }

            model.b1[j] -= lr * g;
        }

        // Tahap 5: update embedding.
        for (int c = 0; c < C; ++c) {
            for (int e = 0; e < E; ++e) {
                model.emb[ctx[c]][e] -= lr * dx[c * E + e];
            }
        }
    }

    return loss / steps;
}


int gemind_neural_v2_evaluate(
    const unsigned char* data,
    int n,
    int start,
    int max_samples,
    float* out_loss,
    float* out_accuracy,
    int* out_samples
) {
    if (!data || !out_loss || !out_accuracy || !out_samples ||
        n <= 0 || start < C || start >= n ||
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

        unsigned char ctx[C];

        for (int c = 0; c < C; ++c)
            ctx[c] = data[pos - C + c];

        forward(ctx, x, h, p);

        int target = data[pos];
        int predicted = 0;

        for (int k = 1; k < V; ++k) {
            if (p[k] > p[predicted])
                predicted = k;
        }

        total_loss -= std::log(std::max(p[target], 1e-9f));

        if (predicted == target)
            ++correct;
    }

    *out_loss = static_cast<float>(total_loss / samples);
    *out_accuracy = static_cast<float>(correct) / samples;
    *out_samples = samples;

    return 1;
}

int gemind_neural_v2_generate(
    const unsigned char* prefix,
    int prefix_len,
    unsigned char* output,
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

    unsigned char ctx[C];
    std::memset(ctx, '\n', C);

    for (int i = 0; i < prefix_len; ++i) {
        std::memmove(ctx, ctx + 1, C - 1);
        ctx[C - 1] = prefix[i];
    }

    float x[I], h[H], p[V];
    int length = 0;

    while (length < max_len) {
        forward(ctx, x, h, p);

        float total = 0;

        for (int k = 0; k < V; ++k) {
            p[k] = std::pow(
                std::max(p[k], 1e-12f),
                1.0f / temperature
            );
            total += p[k];
        }

        if (!std::isfinite(total) || total <= 0)
            break;

        std::uniform_real_distribution<float> dist(0, total);
        float r = dist(rng);

        int k = 0;

        while (k < V - 1 && (r -= p[k]) > 0)
            ++k;

        if (k == '\n')
            break;

        output[length++] = static_cast<unsigned char>(k);

        std::memmove(ctx, ctx + 1, C - 1);
        ctx[C - 1] = static_cast<unsigned char>(k);
    }

    return length;
}

int gemind_neural_v2_save(const char* path) {
    if (!path || !*path)
        return 0;

    std::lock_guard<std::mutex> lock(model_mutex);

    if (!initialized)
        return 0;

    FILE* f = std::fopen(path, "wb");
    if (!f)
        return 0;

    Header header{};
    std::memcpy(header.magic, "GEMIND2", 7);
    header.version = 2;
    header.payload_size = sizeof(Model);

    bool ok =
        std::fwrite(&header, sizeof(header), 1, f) == 1 &&
        std::fwrite(&model, sizeof(model), 1, f) == 1;

    return std::fclose(f) == 0 && ok;
}

int gemind_neural_v2_load(const char* path) {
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
            std::memcmp(header.magic, "GEMIND2", 7) == 0 &&
            header.version == 2 &&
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

int gemind_neural_v2_ready() {
    std::lock_guard<std::mutex> lock(model_mutex);
    return initialized ? 1 : 0;
}

}
