#include "video_test_movie.h"
#include <fstream>

const char* const kTestMovieExtension = ".y4m";

bool writeTestMovie(const std::string& path, int width, int height, bool rotate90) {
    if (rotate90) return false;  // YUV4MPEG2 has no orientation metadata.
    std::ofstream movie(path, std::ios::binary);
    movie << "YUV4MPEG2 W" << width << " H" << height << " F10:1 Ip A1:1 C420jpeg\n";
    const size_t luma = static_cast<size_t>(width) * height;
    for (int i = 0; i < 10; ++i)
        movie << "FRAME\n" << std::string(luma, i < 5 ? 16 : char(235)) << std::string(luma / 2, char(128));
    return movie.good();
}

void runMainLoopBriefly() {}
