#include <cstdio>
#include <thread>
#include <chrono>

int main(int argc, char *argv[])
{
    std::printf("no_qt_app: started (argc=%d)\n", argc);
    for (int i = 0; i < argc; ++i)
        std::printf("  argv[%d] = %s\n", i, argv[i]);

    // Keep the process alive for a short time so that
    // the test harness can attempt injection / detection
    std::printf("no_qt_app: sleeping for 5 seconds...\n");
    std::this_thread::sleep_for(std::chrono::seconds(5));

    std::printf("no_qt_app: exiting normally\n");
    return 0;
}
