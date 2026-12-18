#ifndef SCHEME_PRO_EXPANDER_H
#define SCHEME_PRO_EXPANDER_H

#include "Datum.h"
#include "Frame.h"

#include <memory>
#include <optional>

namespace Expander {
    // 在 Datum 树上处理派生语法和语法宏
    class Expander {
        // 保存跨顶层 datum 的私有实现和宏展开状态
        // Impl 的具体结构仅在 Expander.cpp 中定义
        struct Impl;
        std::unique_ptr<Impl> impl_;
    public:
        // 创建一个拥有独立宏状态的展开器
        Expander();
        // 在实现文件中销毁隐藏的 Impl 对象
        ~Expander();
        // 转移展开器内部状态
        Expander(Expander&&) noexcept;
        Expander& operator=(Expander&&) noexcept;
        // PImpl 持有唯一实现对象，因此禁止复制
        Expander(const Expander&) = delete;
        Expander& operator=(const Expander&) = delete;

        // 展开一个顶层 datum，宏定义以 nullopt 表示没有运行时表达式
        std::optional<Datum_Utility::Datum> expand_top_level(const Datum_Utility::Datum&);
        // 将宏定义处别名提供给 Analyzer
        // 将宏模板引入的内部名称登记给 Analyzer 的编译期环境
        void register_aliases(Frame::CompileEnv&) const;
    };
}

#endif
