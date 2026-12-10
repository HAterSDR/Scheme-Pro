#ifndef SCHEME_PRO_FRAME_H
#define SCHEME_PRO_FRAME_H

#include "Datum.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Frame {
    // 分析阶段使用：记录名字及其槽位，不保存 Scheme 变量的实际值。
    struct CompileEnv {
        CompileEnv* parent;                       
        std::vector<std::string> local_vars;      
        std::unordered_map<std::string, std::string> introduced_aliases;

        CompileEnv();
        CompileEnv(CompileEnv*, const std::vector<std::string>&);
        std::pair<int, int> resolve(const std::string&) const;
        std::pair<int, int> add(const std::string&);
        void remove_last();
        bool is_global() const;
        void add_alias(const std::string&, const std::string&);
    };

    // 求值阶段使用：按分析时确定的槽位保存实际值，不再按名字查找。
    struct Env : std::enable_shared_from_this<Env> {

        std::shared_ptr<Env> parent;
        std::vector<Datum_Utility::Datum> values;


        explicit Env(std::shared_ptr<Env> parent = {});
        Datum_Utility::Datum get(int depth, int index) const;
        void set(int depth, int index, Datum_Utility::Datum);
        void add(Datum_Utility::Datum);
    };
}

#endif
