from pathlib import Path

base = Path('src/core/trade')


def move(header_name, cpp_name, specs):
    header = base / header_name
    cpp = base / cpp_name
    lines = header.read_text(encoding='utf-8').splitlines()
    out = list(lines)
    defs = []
    desc = specs[0]['desc']

    for spec in sorted(specs, key=lambda s: s['start'], reverse=True):
        start, end = spec['start'], spec['end']
        out[start - 1:end] = spec['decl']

        block = list(spec.get('defsig', []))
        body_range = spec.get('body_range')
        if body_range:
            b0, b1 = body_range
            dedent = spec.get('dedent', 8)
            for line in lines[b0 - 1:b1]:
                block.append(line[dedent:] if line.strip() else '')
        else:
            block.extend(spec.get('body', []))
        defs.insert(0, '\n'.join(block).rstrip())

    header.write_text('\n'.join(out).rstrip() + '\n', encoding='utf-8')

    copyright = '''/*
 * 2026 Hvate
 * All rights reserved.
 *
 * %s — %s
 */
''' % (cpp_name, desc)
    include = '#include "%s"\n' % header_name
    namespace_open = 'namespace ploutus\n{\n    namespace trade\n    {\n\n'
    namespace_close = '\n    } // namespace trade\n} // namespace ploutus\n'
    cpp.write_text(copyright + '\n' + include + '\n' + namespace_open
                   + '\n\n\n'.join(defs) + namespace_close, encoding='utf-8')
    print('wrote %s (%d definitions)' % (cpp_name, len(defs)))


move('order_types_t.h', 'order_types_t.cpp', [
    dict(start=48, end=48, desc='decision_t 构造与保证金估算实现',
         decl=['            decision_t();'],
         defsig=['    decision_t::decision_t() = default;']),
    dict(start=49, end=52,
         decl=['            explicit decision_t(const place_order_t::direction_t direction);'],
         defsig=['    decision_t::decision_t(const place_order_t::direction_t direction)',
                 '      : direction_(direction)'],
         body_range=(51, 52)),
    dict(start=54, end=57,
         decl=['            decision_t(const bool accept, const order_result_t::reject_reason_t reason, const place_order_t::direction_t direction);'],
         defsig=['    decision_t::decision_t(const bool accept, const order_result_t::reject_reason_t reason, const place_order_t::direction_t direction)',
                 '      : accept_(accept), direction_(direction), reason_(reason)'],
         body_range=(56, 57)),
    dict(start=59, end=59,
         decl=['            bool accept() const;'],
         defsig=['    bool decision_t::accept() const'],
         body=['    {', '        return accept_;', '    }']),
    dict(start=61, end=61,
         decl=['            order_result_t::reject_reason_t reason() const;'],
         defsig=['    order_result_t::reject_reason_t decision_t::reason() const'],
         body=['    {', '        return reason_;', '    }']),
    dict(start=63, end=63,
         decl=['            place_order_t::direction_t direction() const;'],
         defsig=['    place_order_t::direction_t decision_t::direction() const'],
         body=['    {', '        return direction_;', '    }']),
    dict(start=135, end=151,
         decl=['    margin_estimate_t estimate_margin(const ledger_view_t& view, const place_order_t& order);'],
         defsig=['    margin_estimate_t estimate_margin(const ledger_view_t& view, const place_order_t& order)'],
         body_range=(136, 151), dedent=0),
])


move('order_rules_t.h', 'order_rules_t.cpp', [
    dict(start=56, end=70, desc='准入规则链实现',
         decl=['            decision_t check(const order_context_t& context, decision_state_t&) const override;'],
         defsig=['    decision_t price_limit_rule_t::check(const order_context_t& context, decision_state_t&) const'],
         body_range=(57, 70)),
    dict(start=76, end=106,
         decl=['            decision_t check(const order_context_t& context, decision_state_t&) const override;'],
         defsig=['    decision_t max_size_rule_t::check(const order_context_t& context, decision_state_t&) const'],
         body_range=(77, 106)),
    dict(start=112, end=176,
         decl=['            decision_t check(const order_context_t& context, decision_state_t& state) const override;'],
         defsig=['    decision_t direction_rule_t::check(const order_context_t& context, decision_state_t& state) const'],
         body_range=(113, 176)),
    dict(start=182, end=195,
         decl=['            decision_t check(const order_context_t& context, decision_state_t& state) const override;'],
         defsig=['    decision_t margin_rule_t::check(const order_context_t& context, decision_state_t& state) const'],
         body_range=(183, 195)),
    dict(start=201, end=217,
         decl=['            decision_t check(const order_context_t& context, decision_state_t&) const override;'],
         defsig=['    decision_t self_trade_rule_t::check(const order_context_t& context, decision_state_t&) const'],
         body_range=(202, 217)),
    dict(start=223, end=226,
         decl=['            void add(std::unique_ptr<order_rule_i> rule);'],
         defsig=['    void rule_chain_t::add(std::unique_ptr<order_rule_i> rule)'],
         body_range=(224, 226)),
    dict(start=228, end=240,
         decl=['            decision_t check(const order_context_t& context) const;'],
         defsig=['    decision_t rule_chain_t::check(const order_context_t& context) const'],
         body_range=(229, 240)),
])


move('order_router_t.h', 'order_router_t.cpp', [
    dict(start=48, end=52, desc='回报路由实现',
         decl=['            void add(const uint64_t id, const std::shared_ptr<receptor_i>& receptor);'],
         defsig=['    void order_router_t::add(const uint64_t id, const std::shared_ptr<receptor_i>& receptor)'],
         body_range=(49, 52)),
    dict(start=54, end=58,
         decl=['            bool has_receptor_for_test(const uint64_t id) const;'],
         defsig=['    bool order_router_t::has_receptor_for_test(const uint64_t id) const'],
         body_range=(55, 58)),
    dict(start=60, end=64,
         decl=['            void remove(const uint64_t id);'],
         defsig=['    void order_router_t::remove(const uint64_t id)'],
         body_range=(61, 64)),
    dict(start=66, end=88,
         decl=['            void route(const order_result_t& result);'],
         defsig=['    void order_router_t::route(const order_result_t& result)'],
         body_range=(67, 88)),
])


ledger_specs = [
    dict(start=69, end=74, desc='唯一账本实现',
         decl=['            explicit order_ledger_t(const bool allow_close_today);'],
         defsig=['    order_ledger_t::order_ledger_t(const bool allow_close_today)',
                 '      : allow_close_today_(allow_close_today)'],
         body_range=(71, 74)),
    dict(start=76, end=129, decl=['            void reload_config();'],
         defsig=['    void order_ledger_t::reload_config()'], body_range=(77, 129)),
    dict(start=131, end=163, decl=['            void reload_position();'],
         defsig=['    void order_ledger_t::reload_position()'], body_range=(132, 163)),
    dict(start=165, end=169, decl=['            void reset_margin(const long diff);'],
         defsig=['    void order_ledger_t::reset_margin(const long diff)'], body_range=(166, 169)),
    dict(start=171, end=184, decl=['            void update_price_limits(const std::string& contract, const double max_price, const double min_price);'],
         defsig=['    void order_ledger_t::update_price_limits(const std::string& contract, const double max_price, const double min_price)'],
         body_range=(172, 184)),
    dict(start=186, end=222, decl=['            ledger_view_t view(const std::string& contract) const;'],
         defsig=['    ledger_view_t order_ledger_t::view(const std::string& contract) const'], body_range=(187, 222)),
    dict(start=224, end=240, decl=['            uint64_t owner_id(const std::shared_ptr<receptor_i>& receptor);'],
         defsig=['    uint64_t order_ledger_t::owner_id(const std::shared_ptr<receptor_i>& receptor)'],
         body_range=(225, 240)),
    dict(start=242, end=252, decl=['            strategy_position_state_t strategy_position(const uint64_t owner, const std::string& contract) const;'],
         defsig=['    strategy_position_state_t order_ledger_t::strategy_position(const uint64_t owner, const std::string& contract) const'],
         body_range=(243, 252)),
    dict(start=254, end=267, decl=['            int64_t strategy_inflight_volume(const uint64_t owner, const std::string& contract) const;'],
         defsig=['    int64_t order_ledger_t::strategy_inflight_volume(const uint64_t owner, const std::string& contract) const'],
         body_range=(255, 267)),
    dict(start=270, end=292,
         decl=['            void place(const uint64_t id, const decision_t& decision,',
               '                const place_order_t& order, const order_result_t& initial_result,',
               '                const uint64_t owner = 0);'],
         defsig=['    void order_ledger_t::place(const uint64_t id, const decision_t& decision,',
                 '        const place_order_t& order, const order_result_t& initial_result,',
                 '        const uint64_t owner)'],
         body_range=(273, 292)),
    dict(start=295, end=402, decl=['            bool apply(const uint64_t strategy_id, const order_result_t& incoming);'],
         defsig=['    bool order_ledger_t::apply(const uint64_t strategy_id, const order_result_t& incoming)'],
         body_range=(296, 402)),
    dict(start=404, end=440, decl=['            void on_position(const query_position_t& position);'],
         defsig=['    void order_ledger_t::on_position(const query_position_t& position)'], body_range=(405, 440)),
    dict(start=442, end=456, decl=['            void on_capital(const query_customercapital_t& capital);'],
         defsig=['    void order_ledger_t::on_capital(const query_customercapital_t& capital)'], body_range=(443, 456)),
    dict(start=458, end=468, decl=['            void map_id(const uint64_t td_id, const uint64_t strategy_id);'],
         defsig=['    void order_ledger_t::map_id(const uint64_t td_id, const uint64_t strategy_id)'],
         body_range=(459, 468)),
    dict(start=470, end=475, decl=['            uint64_t translate(const uint64_t td_id) const;'],
         defsig=['    uint64_t order_ledger_t::translate(const uint64_t td_id) const'], body_range=(471, 475)),
    dict(start=477, end=487, decl=['            bool rget(const uint64_t strategy_id, uint64_t& td_id) const;'],
         defsig=['    bool order_ledger_t::rget(const uint64_t strategy_id, uint64_t& td_id) const'],
         body_range=(478, 487)),
    dict(start=489, end=500, decl=['            void clean(const uint64_t td_id);'],
         defsig=['    void order_ledger_t::clean(const uint64_t td_id)'], body_range=(490, 500)),
    dict(start=502, end=507, decl=['            order_result_t result_for(const uint64_t strategy_id) const;'],
         defsig=['    order_result_t order_ledger_t::result_for(const uint64_t strategy_id) const'],
         body_range=(503, 507)),
    dict(start=509, end=513, decl=['            std::size_t tracked_order_count() const;'],
         defsig=['    std::size_t order_ledger_t::tracked_order_count() const'], body_range=(510, 513)),
    dict(start=515, end=519, decl=['            bool has_tracked_order(const uint64_t strategy_id) const;'],
         defsig=['    bool order_ledger_t::has_tracked_order(const uint64_t strategy_id) const'],
         body_range=(516, 519)),
    dict(start=559, end=595, decl=['            self_trade_view_t build_self_trade_view(const std::string& contract) const;'],
         defsig=['    self_trade_view_t order_ledger_t::build_self_trade_view(const std::string& contract) const'],
         body_range=(560, 595)),
    dict(start=597, end=614, decl=['            static position_snapshot_t snapshot(const position_t& position);'],
         defsig=['    position_snapshot_t order_ledger_t::snapshot(const position_t& position)'],
         body_range=(598, 614)),
    dict(start=616, end=624, decl=['            double total_margin_cost() const;'],
         defsig=['    double order_ledger_t::total_margin_cost() const'], body_range=(617, 624)),
    dict(start=626, end=635, decl=['            double calc_margin_cost(const std::string& contract, const position_t& position) const;'],
         defsig=['    double order_ledger_t::calc_margin_cost(const std::string& contract, const position_t& position) const'],
         body_range=(627, 635)),
    dict(start=637, end=666, decl=['            static void add_processing(position_t& position, const place_order_t::direction_t direction, const int64_t volume, const bool undo);'],
         defsig=['    void order_ledger_t::add_processing(position_t& position, const place_order_t::direction_t direction, const int64_t volume, const bool undo)'],
         body_range=(638, 666)),
]

move('order_ledger_t.h', 'order_ledger_t.cpp', ledger_specs)
