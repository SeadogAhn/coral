#include <coral/coral.h>
#include <iostream>
#include <numeric>

int main() {
    coral::thread_pool pool(4);
    std::vector<int> inputs(100);
    std::iota(inputs.begin(), inputs.end(), 1);

    const auto squares = pool.parallel_map(inputs, [](const int& x) {
        return x * x;
    });

    double sum = 0.0, mean = 0.0, var = 0.0;
    coral::mean_var(squares, sum, mean, var);

    std::cout << "Parallel sum of 1..100 squares = " << static_cast<long long>(sum)
              << " (mean=" << mean << ", median=" << coral::median(squares) << ")\n";
    return 0;
}
