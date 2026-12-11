#include "order_manager.hpp"

using namespace Moocow;

int main()
{
    pinThreadToCore(1);
    OrderManager om;
    om.run();
}