#include <pthread.h>
#include <sched.h>

namespace Moocow
{

inline void pinThreadToCore(int coreId)
{
    // cpu_set_t is a linux/glibc data structure used to define a set of cpu's
    // First we will create one
    cpu_set_t set;

    // Then we need to clear out this set
    CPU_ZERO(&set);

    // Now lets add the CPU we want to the set
    CPU_SET(coreId, &set);

    // Apply it, make sure it is successful, returns 0 on success
    if (pthread_setaffinity_np(pthread_self(), sizeof(set), &set))
    {
        std::cerr << "ERROR: Failed to pin thread to core: " << coreId << '\n';
    }
}

} // namespace Moocow