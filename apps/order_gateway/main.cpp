#include <iostream>
#include <moocow/spsc_queue.hpp>

Moocow::SPSCQueue<int, 1024> q;

int main(int, char**){
    std::cout << "Hello, from Moocow-EMS!\n";
}
