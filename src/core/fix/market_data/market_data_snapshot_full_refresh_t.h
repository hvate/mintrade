/*
 * 2026 Hvate
 * All rights reserved.
 *
 * market_data_snapshot_full_refresh_t — FIX MarketDataSnapshotFullRefresh（MsgType=W）的字段读写：一份完整的行情快照。
 */
#ifndef __PLOUTUS_FIX_MARKET_DATA_MARKET_DATA_SNAPSHOT_FULL_REFRESH_T__
#define __PLOUTUS_FIX_MARKET_DATA_MARKET_DATA_SNAPSHOT_FULL_REFRESH_T__

#include "fix/component/instrument_t.h"
#include "fix/message_i.h"
#include "fix/types/fix_types.h"
#include "fix/types/optional_field_t.h"
#include "fix/types/utc_timestamp_t.h"

#include <cstddef>
#include <vector>

namespace ploutus
{
    namespace fix
    {
        namespace market_data
        {
            class md_full_grp_t
            {
                public:
                    int& no_md_entries()
                    {
                        return no_md_entries_;
                    }

                    const int& no_md_entries() const
                    {
                        return no_md_entries_;
                    }

                    types::md_entry_type_t& md_entry_type(std::size_t index)
                    {
                        return entry(index).md_entry_type_;
                    }

                    const types::md_entry_type_t& md_entry_type(std::size_t index) const
                    {
                        return entry(index).md_entry_type_;
                    }

                    types::optional_field_t<types::price_t>& md_entry_px(std::size_t index)
                    {
                        return entry(index).md_entry_px_;
                    }

                    const types::optional_field_t<types::price_t>& md_entry_px(std::size_t index) const
                    {
                        return entry(index).md_entry_px_;
                    }

                    types::optional_field_t<types::qty_t>& md_entry_size(std::size_t index)
                    {
                        return entry(index).md_entry_size_;
                    }

                    const types::optional_field_t<types::qty_t>& md_entry_size(std::size_t index) const
                    {
                        return entry(index).md_entry_size_;
                    }

                private:
                    struct md_entry_t
                    {
                        types::md_entry_type_t md_entry_type_ = types::md_entry_type_t::TRADE;
                        types::optional_field_t<types::price_t> md_entry_px_;
                        types::optional_field_t<types::qty_t> md_entry_size_;
                    };

                    md_entry_t& entry(std::size_t index)
                    {
                        if (md_entries_.size() <= index) md_entries_.resize(index + 1);
                        return md_entries_[index];
                    }

                    const md_entry_t& entry(std::size_t index) const
                    {
                        return md_entries_.at(index);
                    }

                    int no_md_entries_ = 0;
                    std::vector<md_entry_t> md_entries_;
            };

            class market_data_snapshot_full_refresh_t : public message_i
            {
                public:
                    types::msg_type_t msg_type() const override
                    {
                        return types::msg_type_t::MARKET_DATA_SNAPSHOT_FULL_REFRESH;
                    }

                    component::instrument_t& instrument()
                    {
                        return instrument_;
                    }

                    const component::instrument_t& instrument() const
                    {
                        return instrument_;
                    }

                    md_full_grp_t& md_full_grp()
                    {
                        return md_full_grp_;
                    }

                    const md_full_grp_t& md_full_grp() const
                    {
                        return md_full_grp_;
                    }

                    types::optional_field_t<types::utc_timestamp_t>& sending_time()
                    {
                        return sending_time_;
                    }

                    const types::optional_field_t<types::utc_timestamp_t>& sending_time() const
                    {
                        return sending_time_;
                    }

                private:
                    component::instrument_t instrument_;
                    md_full_grp_t md_full_grp_;
                    types::optional_field_t<types::utc_timestamp_t> sending_time_;
            };
        }
    }
}

#endif
