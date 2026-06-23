/*
 * 2026 Hvate
 * All rights reserved.
 *
 * FIX InstrmtMDReqGrp (NoRelatedSym + Instrument repeating group).
 */

#ifndef __PLOUTUS_FIX_COMPONENT_INSTRMT_MD_REQ_GRP_T__
#define __PLOUTUS_FIX_COMPONENT_INSTRMT_MD_REQ_GRP_T__

#include "fix/component/instrument_t.h"

#include <cstddef>
#include <vector>

namespace ploutus
{
    namespace fix
    {
        namespace component
        {
            class instrmt_md_req_grp_t
            {
                public:
                    int& no_related_sym()
                    {
                        return no_related_sym_;
                    }

                    const int& no_related_sym() const
                    {
                        return no_related_sym_;
                    }

                    instrument_t& instrument(std::size_t index)
                    {
                        if (instruments_.size() <= index)
                        {
                            instruments_.resize(index + 1);
                        }
                        return instruments_[index];
                    }

                    const instrument_t& instrument(std::size_t index) const
                    {
                        return instruments_.at(index);
                    }

                private:
                    int no_related_sym_ = 0;
                    std::vector<instrument_t> instruments_;
            };
        }
    }
}

#endif
