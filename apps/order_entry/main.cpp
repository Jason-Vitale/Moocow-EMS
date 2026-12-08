#include <iostream>
#include <moocow/shm_manager.hpp>
#include <moocow/spsc_queue.hpp>

Moocow::SPSCQueue<int, 1024> q;

int main(int, char **)
{
    std::cout << "Hello, from Moocow-EMS!\n";

    using Q = Moocow::SPSCQueue<int, 1024>;

    auto owner = Moocow::ShmRegion::create("/moocow_test", Moocow::region_bytes<Q>());
    Q &producer = Moocow::create_in<Q>(owner);

    auto peer = Moocow::ShmRegion::attach("/moocow_test");
    Q &consumer = Moocow::attach_to<Q>(peer);

    producer.try_push(42);
    int out = 0;
    consumer.try_pop(out);
    std::cout << "popped " << out << '\n'; // expect 42
}
