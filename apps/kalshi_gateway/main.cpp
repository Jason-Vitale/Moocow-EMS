#include "kalshi_gateway.hpp"
#include "kalshi_rest.hpp"
#include "sim_venue.hpp"

#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>

using namespace Moocow;

namespace
{
std::string env(const char *name, const char *fallback = "")
{
    const char *v = std::getenv(name);
    return v ? v : fallback;
}
} // namespace

// Configuration, all from the environment:
//   KALSHI_KEY_ID            API key id. Unset = simulator, no network.
//   KALSHI_PRIVATE_KEY_PATH  PEM private key (RSA or Ed25519)
//   KALSHI_BASE_URL          default https://external-api.demo.kalshi.co (demo)
//   KALSHI_INSTRUMENTS       CSV of "instrument_id,ticker"
//   KALSHI_MAX_ORDER_QTY     fat-finger limit per order, default 1000
int main(int, char **)
{
    try
    {
        Kalshi::InstrumentMap instruments;
        if (const auto path = env("KALSHI_INSTRUMENTS"); !path.empty())
            instruments = Kalshi::InstrumentMap::fromFile(path);

        Kalshi::RiskLimits limits;
        if (const auto q = env("KALSHI_MAX_ORDER_QTY"); !q.empty())
            limits.max_order_qty = static_cast<Qty>(std::stoul(q));

        std::unique_ptr<Kalshi::Venue> venue;
        const auto keyId = env("KALSHI_KEY_ID");
        if (keyId.empty())
        {
            std::cout << "KALSHI_KEY_ID not set: running against the simulator\n";
            venue = std::make_unique<Kalshi::SimVenue>();
        }
        else
        {
            const auto baseUrl = env("KALSHI_BASE_URL", "https://external-api.demo.kalshi.co");
            auto signer = Kalshi::Signer::fromPemFile(env("KALSHI_PRIVATE_KEY_PATH"));
            if (!signer.isEd25519())
                std::cout << "Note: RSA keys take ~1ms to sign; Ed25519 keys are much faster\n";

            auto rest = std::make_unique<Kalshi::RestClient>(baseUrl, keyId, std::move(signer));
            std::cout << "Connecting to " << baseUrl << " ...\n";
            if (auto err = rest->connect())
            {
                std::cerr << *err << '\n';
                return 1;
            }
            std::cout << "Connected, key accepted\n";
            venue = std::move(rest);
        }

        std::cout << instruments.size() << " instruments loaded, max order qty "
                  << limits.max_order_qty << '\n';

        pinThreadToCore(3);
        KalshiGateway gwy(*venue, instruments, limits);
        gwy.run();
    }
    catch (const std::exception &e)
    {
        std::cerr << "kalshi_gateway: " << e.what() << '\n';
        return 1;
    }
}
