/*
 * Ping Xu 2018
 * All right reserved
 */

#include <wind_high/md_exchange_t.h>
#include <ploutus/exchange/md_replayer_t.h>
#include <ploutus/exchange/td_sim_i.h>
#include <ploutus/exchange/td_market_t.h>
#include <ploutus/exchange/td_pats_t.h>

#include <memory>
#include <cassert>
#include "export.h"

using namespace std;
using namespace ploutus::i;
using namespace ploutus::exchange;
using ploutus::exchange::td_pats_t;
using ploutus::exchange::td_market_t;

extern "C"
{
    C_MOD_API void * new_td_pats(void * md)
    {
        return new shared_ptr<ploutus::i::sender_i>(
            new td_pats_t(*(static_cast<shared_ptr<sender_i>*>(md))));
    }
    C_MOD_API void * new_td_market(void * md, double slippage)
    {
        return new shared_ptr<ploutus::i::sender_i>(
            new td_market_t(*(static_cast<shared_ptr<sender_i>*>(md)), slippage));
    }
    C_MOD_API bool td_market_reset(void * td)
    {
        auto td_market = dynamic_pointer_cast<td_market_t>(*(static_cast<shared_ptr<sender_i>*>(td)));
        return td_market->reset();
    }
    C_MOD_API void del_simtd(void * td)
    {
        delete static_cast<shared_ptr<ploutus::i::sender_i> *>(td);
    }
    C_MOD_API void simtd_subscribe(void * td, const char * symbol)
    {
        auto simtd = dynamic_pointer_cast<td_sim_i>(
            *(static_cast<shared_ptr<sender_i>*>(td)));
        simtd->subscribe(symbol);
    }
    C_MOD_API void simtd_unsubscribe(void * td)
    {
        auto simtd= dynamic_pointer_cast<td_sim_i>(
            *(static_cast<shared_ptr<sender_i>*>(td)));
        simtd->unsubscribe();
    }
    C_MOD_API void simtd_process(void *td)
    {
        auto simtd= dynamic_pointer_cast<td_sim_i>(
            *(static_cast<shared_ptr<sender_i>*>(td)));
        simtd->process_orders();
    }
    
    C_MOD_API void * new_md_replayer(
        const char * files[],
        size_t filenum)
    {
        return new shared_ptr<ploutus::i::sender_i>(
            new md_replayer_t(
                std::vector<boost::filesystem::path>(
                    files, files + filenum)));
    }
    C_MOD_API size_t md_replayer_run(void * md, size_t steps)
    {
        assert(md);
        auto replayer = dynamic_pointer_cast<md_replayer_t>(
            *(static_cast<shared_ptr<sender_i>*>(md)));
        return replayer->run(steps);
    }
    C_MOD_API void del_simmd(void * md)
    {
        delete static_cast<shared_ptr<ploutus::i::sender_i> *>(md);
    }
}
    
