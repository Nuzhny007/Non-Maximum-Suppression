#include "nms/nms.hpp"
#include "nms/opencv.hpp"

#include <opencv2/core.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <exception>
#include <iomanip>
#include <initializer_list>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using nms::Detection;
using nms::Rect;

enum class Mode
{
    RectNms,
    DetectionNms,
    SoftNms
};

struct DemoCase
{
    std::string name;
    Mode mode = Mode::RectNms;
    std::vector<Detection> detections;
    nms::NmsOptions nmsOptions;
    nms::SoftNmsOptions softOptions;
};

Detection makeDetection(int x1, int y1, int x2, int y2, float score)
{
    return Detection{ Rect{ x1, y1, x2 - x1, y2 - y1 }, score };
}

std::vector<DemoCase> makeCases()
{
    std::vector<DemoCase> cases;

    nms::NmsOptions rectOptions;
    rectOptions.iouThreshold = 0.3;
    rectOptions.minNeighbors = 1;

    auto addRectCase = [&cases, &rectOptions](const char* name,
                                             std::initializer_list<Detection> detections) {
        DemoCase demoCase;
        demoCase.name = name;
        demoCase.mode = Mode::RectNms;
        demoCase.detections = detections;
        demoCase.nmsOptions = rectOptions;
        cases.push_back(std::move(demoCase));
    };

    addRectCase("only-rect-0",
                { makeDetection(114, 60, 178, 124, 0.0f),
                  makeDetection(120, 60, 184, 124, 0.0f),
                  makeDetection(114, 66, 178, 130, 0.0f) });

    addRectCase("only-rect-1",
                { makeDetection(12, 84, 140, 212, 0.0f),
                  makeDetection(24, 84, 152, 212, 0.0f),
                  makeDetection(12, 96, 140, 224, 0.0f),
                  makeDetection(36, 84, 164, 212, 0.0f),
                  makeDetection(24, 96, 152, 224, 0.0f),
                  makeDetection(24, 108, 152, 236, 0.0f) });

    addRectCase("only-rect-2",
                { makeDetection(12, 30, 76, 94, 0.0f),
                  makeDetection(12, 36, 76, 100, 0.0f),
                  makeDetection(72, 36, 200, 164, 0.0f),
                  makeDetection(84, 48, 212, 176, 0.0f),
                  makeDetection(1, 1, 40, 40, 0.0f) });

    auto addScoreCase = [&cases](const char* name,
                                 std::initializer_list<Detection> detections,
                                 double minScoreSum) {
        DemoCase demoCase;
        demoCase.name = name;
        demoCase.mode = Mode::DetectionNms;
        demoCase.detections = detections;
        demoCase.nmsOptions.iouThreshold = 0.3;
        demoCase.nmsOptions.minNeighbors = 1;
        demoCase.nmsOptions.minScoreSum = minScoreSum;
        cases.push_back(std::move(demoCase));
    };

    const std::initializer_list<Detection> scoreDetections{
        makeDetection(12, 30, 76, 94, 0.7f),
        makeDetection(12, 36, 76, 110, 0.5f),
        makeDetection(72, 36, 200, 164, 0.3f),
        makeDetection(84, 58, 212, 186, 0.4f),
    };
    addScoreCase("scores", scoreDetections, 0.0);
    addScoreCase("scores-min-sum", scoreDetections, 0.8);

    DemoCase softCase;
    softCase.name = "soft-nms";
    softCase.mode = Mode::SoftNms;
    softCase.detections = {
        makeDetection(12, 30, 76, 94, 0.9f),
        makeDetection(12, 36, 76, 110, 0.7f),
        makeDetection(72, 36, 200, 164, 0.6f),
        makeDetection(84, 58, 212, 186, 0.5f),
    };
    softCase.softOptions.iouThreshold = 0.3;
    softCase.softOptions.scoreThreshold = 0.5;
    softCase.softOptions.method = nms::Method::Gaussian;
    softCase.softOptions.sigma = 0.5;
    cases.push_back(std::move(softCase));

    return cases;
}

std::vector<Detection> runCase(const DemoCase& demoCase)
{
    if (demoCase.mode == Mode::RectNms)
    {
        std::vector<Rect> rects;
        rects.reserve(demoCase.detections.size());
        for (const Detection& detection : demoCase.detections)
            rects.push_back(detection.rect);

        std::vector<Detection> result;
        for (const Rect& rect : nms::nms(rects, demoCase.nmsOptions))
            result.push_back(Detection{ rect, 0.0f });
        return result;
    }

    if (demoCase.mode == Mode::DetectionNms)
        return nms::nms(demoCase.detections, demoCase.nmsOptions);

    return nms::softNms(demoCase.detections, demoCase.softOptions);
}

std::string formatScore(float score)
{
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(2) << score;
    return stream.str();
}

void drawDetections(cv::Mat& image,
                    const std::vector<Detection>& detections,
                    const cv::Scalar& color,
                    bool showScores)
{
    for (const Detection& detection : detections)
    {
        const cv::Rect rect = nms::opencv::toCv(detection.rect);
        cv::rectangle(image, rect, color, 2);
        if (showScores)
        {
            const cv::Point origin(std::max(0, rect.x + 2),
                                   std::max(12, rect.y + rect.height - 4));
            cv::putText(image, formatScore(detection.score), origin,
                        cv::FONT_HERSHEY_SIMPLEX, 0.5,
                        cv::Scalar(220, 220, 220), 1, cv::LINE_AA);
        }
    }
}

void printUsage(std::ostream& stream)
{
    stream << "Usage: nms_demo [case] [--no-gui] [--out PREFIX] [--list]\n"
           << "\n"
           << "Cases: only-rect-0, only-rect-1, only-rect-2, scores,\n"
           << "       scores-min-sum, soft-nms (default)\n"
           << "\n"
           << "  --no-gui    do not open windows; write PREFIX_before.png and PREFIX_after.png\n"
           << "  --out       output file prefix for --no-gui (default: nms_demo)\n"
           << "  --list      list available cases\n"
           << "  --help      show this help\n";
}

} // namespace

int main(int argc, char* argv[])
{
    std::string caseName = "soft-nms";
    std::string outputPrefix = "nms_demo";
    bool noGui = false;
    bool listCases = false;

    for (int i = 1; i < argc; ++i)
    {
        const std::string argument = argv[i];
        if (argument == "--help" || argument == "-h")
        {
            printUsage(std::cout);
            return 0;
        }
        if (argument == "--list")
        {
            listCases = true;
        }
        else if (argument == "--no-gui")
        {
            noGui = true;
        }
        else if (argument == "--out")
        {
            if (i + 1 >= argc)
            {
                std::cerr << "--out requires a prefix\n";
                return 1;
            }
            outputPrefix = argv[++i];
        }
        else if (!argument.empty() && argument[0] == '-')
        {
            std::cerr << "Unknown option: " << argument << "\n\n";
            printUsage(std::cerr);
            return 1;
        }
        else
        {
            caseName = argument;
        }
    }

    const std::vector<DemoCase> cases = makeCases();

    if (listCases)
    {
        for (const DemoCase& demoCase : cases)
            std::cout << demoCase.name << '\n';
        return 0;
    }

    const auto found = std::find_if(cases.begin(), cases.end(),
                                    [&caseName](const DemoCase& demoCase) {
                                        return demoCase.name == caseName;
                                    });
    if (found == cases.end())
    {
        std::cerr << "Unknown case: " << caseName << "\n\n";
        printUsage(std::cerr);
        return 1;
    }

    const DemoCase& demoCase = *found;
    const bool showScores = demoCase.mode != Mode::RectNms;

    int maxX = 0;
    int maxY = 0;
    for (const Detection& detection : demoCase.detections)
    {
        maxX = std::max(maxX, detection.rect.x + detection.rect.width);
        maxY = std::max(maxY, detection.rect.y + detection.rect.height);
    }

    const int margin = 10;
    cv::Mat before(std::max(1, maxY + margin), std::max(1, maxX + margin),
                   CV_8UC3, cv::Scalar(0, 0, 0));
    drawDetections(before, demoCase.detections, cv::Scalar(0, 0, 255), showScores);

    const std::vector<Detection> result = runCase(demoCase);
    cv::Mat after = before.clone();
    drawDetections(after, result, cv::Scalar(0, 255, 0), showScores);

    std::cout << "Case: " << demoCase.name
              << ", input boxes: " << demoCase.detections.size()
              << ", output boxes: " << result.size() << '\n';

    bool showGui = !noGui;
    if (showGui)
    {
        try
        {
            cv::namedWindow("before", cv::WINDOW_AUTOSIZE);
            cv::namedWindow("after", cv::WINDOW_AUTOSIZE);
            cv::imshow("before", before);
            cv::imshow("after", after);
            cv::waitKey(0);
            cv::destroyAllWindows();
        }
        catch (const cv::Exception& exception)
        {
            std::cerr << "GUI is not available: " << exception.what()
                      << "\nSaving images instead.\n";
            showGui = false;
        }
    }

    if (!showGui)
    {
        const std::string beforePath = outputPrefix + "_before.png";
        const std::string afterPath = outputPrefix + "_after.png";
        if (!cv::imwrite(beforePath, before) || !cv::imwrite(afterPath, after))
        {
            std::cerr << "Failed to write " << beforePath << " or " << afterPath << '\n';
            return 1;
        }
        std::cout << "Saved " << beforePath << " and " << afterPath << '\n';
    }

    return 0;
}
