#include <aegiron/aegiron.hpp>

int main() {
    aegiron::Shield shield;
    shield.rate_limit(30.0, 10.0).max_clients(128);

    if (!shield.protect()) {
        return 1;
    }

    aegiron::RequestMetadata request{
        .payload_size = 128,
        .header_count = 4,
        .target_length = 32
    };

    return shield.admit("consumer-example", request) ? 0 : 2;
}
