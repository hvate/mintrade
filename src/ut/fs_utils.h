#ifndef __PLOUTUSTEST_UTILS_H__
#define __PLOUTUSTEST_UTILS_H__
#include <fstream>
#include <boost/filesystem.hpp>
#include <set>

static inline bool _compare_twofile(
    const boost::filesystem::path & f1,
    const boost::filesystem::path & f2)
{
    using namespace std;
    ifstream ifs_gen(f1.string());
    ifstream ifs_gold(f2.string());

    string line_gen, line_gold;
    while (!ifs_gen.eof() && !ifs_gold.eof())
    {
        getline(ifs_gen, line_gen);
        getline(ifs_gold, line_gold);
        if (line_gen != line_gold)
        {
            return false;
        }
    }

    return ifs_gen.eof() && ifs_gold.eof();
}

static inline std::set<boost::filesystem::path> _list_folder(
    const boost::filesystem::path & f)
{
    using namespace boost::filesystem;
    std::set<boost::filesystem::path> files;
    if (!exists(f)
        || !is_directory(f))
    {
        return files;
    }
    directory_iterator end;
    for (directory_iterator i(f); i != end; ++i)
    {

        files.insert(i->path());

    }
    return files;
}

static inline bool _compare_twofolder(
    const boost::filesystem::path & f1,
    const boost::filesystem::path & f2,
    bool compare_file_name = true)
{
    auto files1 = _list_folder(f1);
    auto files2 = _list_folder(f2);
    if (files1.size() != files2.size())
    {
        return false;
    }
    for (auto i1 = files1.begin(), i2 = files2.begin();
        i1 != files1.end() && i2 != files2.end();
        ++i1, ++i2)
    {
        if (compare_file_name && ((*i1).filename() != (*i2).filename()))
        {
            return false;
        }
        if (is_directory(*i1) != is_directory(*i2))
        {
            return false;
        }
        if (!is_directory(*i1))
        {
            if (!_compare_twofile(*i1, *i2))
            {
                return false;
            }
        }
        else
        {
            if (!_compare_twofolder(*i1, *i2))
            {
                return false;
            }
        }
    }
    return true;
}

#endif
