#include "kalshi_gateway.hpp"

using namespace Moocow;

int main(int, char **)
{
    pinThreadToCore(3);
    KalshiGateway gwy;
    gwy.run();
}
