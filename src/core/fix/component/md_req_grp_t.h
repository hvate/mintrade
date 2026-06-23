/*
 * 2026 Hvate
 * All rights reserved.
 *
 * FIX MDReqGrp (NoMDEntryTypes + MDEntryType repeating group).
 */

#ifndef __PLOUTUS_FIX_COMPONENT_MD_REQ_GRP_T__
#define __PLOUTUS_FIX_COMPONENT_MD_REQ_GRP_T__

#include "fix/types/fix_types.h"

#include <cstddef>
#include <vector>

namespace ploutus
{
    namespace fix
    {
        namespace component
        {
            class md_req_grp_t
            {
                public:
                    int& no_md_entry_types()
                    {
                        return no_md_entry_types_;
                    }

                    const int& no_md_entry_types() const
                    {
                        return no_md_entry_types_;
                    }

                    types::md_entry_type_t& md_entry_type(std::size_t index)
                    {
                        if (md_entry_types_.size() <= index)
                        {
                            md_entry_types_.resize(index + 1);
                        }
                        return md_entry_types_[index];
                    }

                    const types::md_entry_type_t& md_entry_type(std::size_t index) const
                    {
                        return md_entry_types_.at(index);
                    }

                private:
                    int no_md_entry_types_ = 0;
                    std::vector<types::md_entry_type_t> md_entry_types_;
            };
        }
    }
}

#endif
