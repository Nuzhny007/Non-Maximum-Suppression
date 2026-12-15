#include "nms/nms.hpp"

#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

struct BenchmarkData
{
    std::vector<cv::Rect> cvRects;
    std::vector<float> scores;
    std::vector<nms::Detection> detections;
};

std::vector<std::size_t> parseSizes(const std::string& text)
{
    std::vector<std::size_t> sizes;
    std::stringstream stream(text);
    std::string token;
    while (std::getline(stream, token, ','))
    {
        if (token.empty())
            throw std::invalid_argument("empty size in --sizes");
        std::size_t consumed = 0;
        const long long value = std::stoll(token, &consumed);
        if (consumed != token.size() || value <= 0)
            throw std::invalid_argument("invalid size in --sizes: " + token);
        sizes.push_back(static_cast<std::size_t>(value));
    }
    if (sizes.empty())
        throw std::invalid_argument("--sizes must not be empty");
    return sizes;
}

BenchmarkData makeData(std::size_t count, std::uint32_t seed)
{
    BenchmarkData data;
    data.cvRects.reserve(count);
    data.scores.reserve(count);
    data.detections.reserve(count);

    std::mt19937 rng(seed);
    constexpr std::size_t boxesPerCluster = 16;
    const std::size_t clusterCount =
        std::max<std::size_t>(1, (count + boxesPerCluster - 1) / boxesPerCluster);

    std::uniform_int_distribution<int> centerDistribution(200, 3800);
    std::uniform_int_distribution<int> jitterDistribution(-20, 20);
    std::uniform_int_distribution<int> sizeDistribution(40, 100);
    std::uniform_real_distribution<float> scoreDistribution(0.01f, 0.99f);

    std::vector<std::pair<int, int>> centers;
    centers.reserve(clusterCount);
    for (std::size_t i = 0; i < clusterCount; ++i)
        centers.emplace_back(centerDistribution(rng), centerDistribution(rng));

    for (std::size_t i = 0; i < count; ++i)
    {
        const auto& center = centers[i / boxesPerCluster];
        const int width = sizeDistribution(rng);
        const int height = sizeDistribution(rng);
        const int x = center.first + jitterDistribution(rng) - width / 2;
        const int y = center.second + jitterDistribution(rng) - height / 2;
        const float score = scoreDistribution(rng);

        data.cvRects.emplace_back(x, y, width, height);
        data.scores.push_back(score);
        data.detections.push_back(nms::Detection{
            nms::Rect{ x, y, width, height }, score });
    }
    return data;
}

void printUsage(std::ostream& stream)
{
    stream << "Usage: nms_benchmark [--sizes N1,N2,...] [--repeat R]\n"
           << "\n"
           << "Default sizes: 1000,10000,100000 (repeat: 1)\n"
           << "Data is generated as dense clusters of overlapping boxes.\n"
           << "The script compares nms::nms with cv::dnn::NMSBoxes.\n";
}

void run(std::size_t count, int repeat)
{
    const BenchmarkData data = makeData(count, 0x5EEDu);

    nms::NmsOptions options;
    options.iouThreshold = 0.3;

    double ourMilliseconds = 0.0;
    double opencvMilliseconds = 0.0;
    std::size_t ourKept = 0;
    std::size_t opencvKept = 0;

    for (int iteration = 0; iteration < repeat; ++iteration)
    {
        const auto ourStart = std::chrono::steady_clock::now();
        const std::vector<nms::Detection> result = nms::nms(data.detections, options);
        const auto ourEnd = std::chrono::steady_clock::now();
        ourMilliseconds +=
            std::chrono::duration<double, std::milli>(ourEnd - ourStart).count();
        ourKept = result.size();

        std::vector<int> indices;
        const auto opencvStart = std::chrono::steady_clock::now();
        cv::dnn::NMSBoxes(data.cvRects, data.scores, 0.0f, 0.3f, indices);
        const auto opencvEnd = std::chrono::steady_clock::now();
        opencvMilliseconds +=
            std::chrono::duration<double, std::milli>(opencvEnd - opencvStart).count();
        opencvKept = indices.size();
    }

    std::cout << std::setw(10) << count
              << std::setw(14) << std::fixed << std::setprecision(2)
              << ourMilliseconds
              << std::setw(14) << opencvMilliseconds
              << std::setw(12) << ourKept
              << std::setw(14) << opencvKept << '\n';
}

} // namespace

int main(int argc, char* argv[])
{
    std::vector<std::size_t> sizes{ 1000, 10000, 100000 };
    int repeat = 1;

    try
    {
        for (int i = 1; i < argc; ++i)
        {
            const std::string argument = argv[i];
            if (argument == "--help" || argument == "-h")
            {
                printUsage(std::cout);
                return 0;
            }
            if (argument == "--sizes")
            {
                if (i + 1 >= argc)
                    throw std::invalid_argument("--sizes requires a value");
                sizes = parseSizes(argv[++i]);
            }
            else if (argument == "--repeat")
            {
                if (i + 1 >= argc)
                    throw std::invalid_argument("--repeat requires a value");
                const std::string value = argv[++i];
                std::size_t consumed = 0;
                repeat = std::stoi(value, &consumed);
                if (consumed != value.size() || repeat <= 0)
                    throw std::invalid_argument("invalid --repeat value: " + value);
            }
            else
            {
                throw std::invalid_argument("unknown argument: " + argument);
            }
        }
    }
    catch (const std::exception& exception)
    {
        std::cerr << exception.what() << "\n\n";
        printUsage(std::cerr);
        return 1;
    }

    std::cout << std::setw(10) << "boxes"
              << std::setw(14) << "nms (ms)"
              << std::setw(14) << "cv (ms)"
              << std::setw(12) << "nms kept"
              << std::setw(14) << "cv kept" << '\n';

    for (const std::size_t size : sizes)
    {
        try
        {
            run(size, repeat);
        }
        catch (const std::exception& exception)
        {
            std::cerr << "Benchmark failed for " << size << " boxes: "
                      << exception.what() << '\n';
            return 1;
        }
    }

    return 0;
}
