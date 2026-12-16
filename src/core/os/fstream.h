/*
 * 2026 Hvate
 * All rights reserved.
 *
 * fstream — ploutus::os 下的文件流别名（std::ofstream / std::ifstream）。
 */
#ifndef __PLOUTUS_OS_FSTREAM__
#define __PLOUTUS_OS_FSTREAM__

#include <fstream>

namespace ploutus
{
    namespace os
    {
        typedef std::ofstream ofstream;
        typedef std::ifstream ifstream;
    }
}

#endif
