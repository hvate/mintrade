/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __LTS_API_CREATE_FUNC_T__
#define __LTS_API_CREATE_FUNC_T__

#include <string>

namespace lts
{
    template<typename api_t>
    class api_create_func_t
    {
    private:
        typedef api_t * (*create_func_t)();
    private:
        static api_t * sse_api()
        {
            return new api_t("SSE");
        }

        static api_t * sze_api()
        {
            return new api_t("SZE");
        }
    public:
        static create_func_t select(const std::string & location)
        {
            return location == "SZE" ? sze_api : sse_api;
        }
    };
}

#endif
