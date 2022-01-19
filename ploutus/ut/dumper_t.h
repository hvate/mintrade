#include "stdafx.h"
#include "CppUnitTest.h"
#include "fs_utils.h"
#include <ploutus/fix/market_data/market_data_snapshot_full_refresh_t.h>
#include <ploutus/fix/market_data/market_data_request_t.h>
#include <ploutus/i/receptor_i.h>
#include <ploutus/i/sender_i.h>
#include <fstream>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace ploutus::i;
using namespace ploutus::fix;
using namespace ploutus::fix::market_data;
using namespace ploutus::fix::types;
using namespace boost::filesystem;
using namespace std;

namespace ut
{
    class dumper_t final : public receptor_i
    {
    private:
        dumper_t(const string & filename)
            : ofs_(filename)
        {
            assert(ofs_.is_open());
        }
    public:
        static std::shared_ptr<dumper_t> new_dumper(
            shared_ptr<sender_i> sender,
            const string & instr,
            const string & filename)
        {
            shared_ptr<market_data_request_t> md_req(new market_data_request_t);
            md_req->subscription_request_type() = subscription_request_type_t::SUBSCRIBE;
            md_req->instrmt_md_req_grp().no_related_sym() = 1;
            md_req->instrmt_md_req_grp().instrument(0).symbol().reset(
                new string_t(instr));
            md_req->md_req_grp().no_md_entry_types() = 4;
            md_req->md_req_grp().md_entry_type(0) = md_entry_type_t::SETTLEMENT_PRICE;
            md_req->md_req_grp().md_entry_type(1) = md_entry_type_t::TRADE_VOLUME;
            md_req->md_req_grp().md_entry_type(2) = md_entry_type_t::BID;
            md_req->md_req_grp().md_entry_type(3) = md_entry_type_t::OFFER;
            auto dumper = shared_ptr<dumper_t>(new dumper_t(filename));
            sender->send(md_req, dumper);
            return dumper;
        }
        ~dumper_t(void)
        {
            ofs_.close();
        }
        dumper_t(const dumper_t &) = delete;
        dumper_t & operator = (const dumper_t &) = delete;
        virtual void recv(shared_ptr<message_i> rsp) final
        {
            assert(rsp->msg_type() == msg_type_t::MARKET_DATA_SNAPSHOT_FULL_REFRESH);
            const market_data_snapshot_full_refresh_t & md
                = static_cast<const market_data_snapshot_full_refresh_t &>(*rsp.get());
            assert(md.md_full_grp().no_md_entries() >= 4);
            assert(md.md_full_grp().md_entry_type(0) == md_entry_type_t::SETTLEMENT_PRICE);
            assert(md.md_full_grp().md_entry_type(1) == md_entry_type_t::TRADE_VOLUME);
            assert(md.md_full_grp().md_entry_type(2) == md_entry_type_t::BID);
            assert(md.md_full_grp().md_entry_type(3) == md_entry_type_t::OFFER);

            ofs_ << string(*md.md_full_grp().md_entry_date(0)) << '\t'
                << string(*md.md_full_grp().md_entry_time(0)) << '\t'
                << *md.md_full_grp().md_entry_px(0) << '\t'
                << static_cast<uint64_t>(*md.md_full_grp().md_entry_size(1)) << '\t'
                << *md.md_full_grp().md_entry_px(2) << '\t'
                << static_cast<uint64_t>(*md.md_full_grp().md_entry_size(2)) << '\t'
                << *md.md_full_grp().md_entry_px(3) << '\t'
                << static_cast<uint64_t>(*md.md_full_grp().md_entry_size(3)) << '\t'
                << endl;
        }
    private:
        ofstream ofs_;
    };
}