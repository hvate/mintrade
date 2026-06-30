#pragma once
/*
 * 2026 Hvate
 * All rights reserved.
 *
 * ini_file — OES 风格 INI 配置文件读取。
 */
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace oes
{
    class ini_file
    {
        public:
            void read(std::string_view path)
            {
                values_.clear();
                std::ifstream ifs{std::string(path)};
                if (!ifs) 
                {
                    return;
                }
                std::string line;
                std::string section;
                while (std::getline(ifs, line)) 
                {
                    trim(line);
                    if (line.empty() || line[0] == '#' || line[0] == ';') 
                    {
                        continue;
                    }

                    if (line.front() == '[' && line.back() == ']') 
                    {
                        section = line.substr(1, line.size() - 2);
                        continue;
                    }

                    const auto pos = line.find('=');
                    if (pos == std::string::npos) 
                    {
                        continue;
                    }

                    auto key = line.substr(0, pos);
                    auto value = line.substr(pos + 1);
                    trim(key);
                    trim(value);
                    values_[make_key(section, key)] = value;
                }
            }

            void write(std::string_view path) const
            {
                const std::string path_str(path);
                std::ifstream ifs(path_str);
                std::ostringstream oss;
                if (ifs) 
                {
                    std::string line;
                    std::string section;
                    while (std::getline(ifs, line)) 
                    {
                        auto original = line;
                        trim(line);
                        if (!line.empty() && line.front() == '[' && line.back() == ']') 
                        {
                            section = line.substr(1, line.size() - 2);
                            oss << original << '\n';
                            continue;
                        }

                        const auto pos = line.find('=');
                        if (pos != std::string::npos) 
                        {
                            auto key = line.substr(0, pos);
                            trim(key);
                            const auto full_key = make_key(section, key);
                            const auto it = values_.find(full_key);
                            if (it != values_.end()) 
                            {
                                oss << key << " = " << it->second << '\n';
                                continue;
                            }
                        }
                        oss << original << '\n';
                    }
                } 
                else 
                {
                    for (const auto& entry : values_) 
                    {
                        const auto slash = entry.first.find('/');
                        if (slash == std::string::npos) 
                        {
                            oss << entry.first << " = " << entry.second << '\n';
                        } 
                        else 
                        {
                            const auto section = entry.first.substr(0, slash);
                            const auto key = entry.first.substr(slash + 1);
                            oss << '[' << section << "]\n"
                                << key << " = " << entry.second << '\n';
                        }
                    }
                }

                std::ofstream ofs(path_str, std::ios::trunc);
                ofs << oss.str();
            }

            std::optional<std::string> get(std::string_view path) const
            {
                const auto it = values_.find(std::string(path));
                if (it == values_.end()) 
                {
                    return std::nullopt;
                }
                return it->second;
            }

            void put(const std::string& path, const std::string& value)
            {
                values_[path] = value;
            }

            struct path_type
            {
                std::string path;
                char separator;

                path_type(const char* p, char sep) : path(p), separator(sep)
                {
                    (void)separator;
                }
            };

            void put(const path_type& key, const std::string& value)
            {
                put(key.path, value);
            }

        private:
            static void trim(std::string& s)
            {
                const auto start = s.find_first_not_of(" \t\r\n");
                if (start == std::string::npos) {
                    s.clear();
                    return;
                }

                const auto end = s.find_last_not_of(" \t\r\n");
                s = s.substr(start, end - start + 1);
            }

            static std::string make_key(const std::string& section, const std::string& key)
            {
                if (section.empty()) 
                {
                    return key;
                }
                return section + '/' + key;
            }

            std::map<std::string, std::string> values_;
    };

        inline void read_ini(std::string_view path, ini_file& tree)
        {
            tree.read(path);
        }

        inline void write_ini(std::string_view path, const ini_file& tree)
        {
            tree.write(path);
        }

}  // namespace oes
