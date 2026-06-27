#!/bin/bash
# Build (if needed) and run C++ backtest / replay demos from the repository root.
#
# Usage:
#   bash scripts/run-cpp-demos.sh [group]
#   PLOUTUS_CPP_DEMO_GROUP=core bash scripts/run-cpp-demos.sh
#
# Groups (25 offline demos + optional middleware / CTP when built):
#   core      — all replay-safe demos (default; no CTP / RabbitMQ / ZMQ)
#   backtest  — quick smoke: 3 factor / regression demos only
#   replay    — generate / verify / dump tick & market_update
#   signal    — Signal Server demos + conf / factor browse
#   query     — query_dumper_t mock Td
#   bridge    — bridge_marketdata + bridge regression feed
#   pricer    — cond_trader, model_dumper, order_handler, dry-run, …
#   middleware — demo_amqsvr + demo_amqmd and/or demo_zmqsvr + demo_zmqmd (if built)
#   ctp       — demo_ctp_live --strategy with PLOUTUS_DEMO_DRY_RUN=1 (if built + config)
#   all       — core + middleware (skip missing) + ctp dry-run (skip if no config)
#   list      — print groups and demo names
#
# See src/examples/cpp/README.md for per-demo env vars.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "${ROOT}"

export PLOUTUS_CONFIG_DIR="${PLOUTUS_CONFIG_DIR:-${ROOT}/config}"
export PLOUTUS_REPLAY_DIR="${PLOUTUS_REPLAY_DIR:-${ROOT}/src/examples/python/replayed_futures}"
export PLOUTUS_TRADING_DAY="${PLOUTUS_TRADING_DAY:-20161111}"
export PLOUTUS_CONTRACT="${PLOUTUS_CONTRACT:-rb1705}"

BUILD_DIR="${BUILD_DIR:-build}"
DEMO_DIR="${BUILD_DIR}/bin"

GROUP="${1:-${PLOUTUS_CPP_DEMO_GROUP:-core}}"

DEMO_backtest=(
    demo_historical_tick_replay
    demo_market_update_backtest
    demo_live_trading_system
)

DEMO_replay=(
    demo_generate_replay_sample
    demo_verify_replay_sample
    demo_tick_replay_dump
    demo_dump_market_update
)

DEMO_signal=(
    demo_list_signals_conf
    demo_signal_factor_print
    demo_signal_local_sub
    demo_signal_single_factor
    demo_bar_factor
    demo_print_market_update_factors
)

DEMO_query=(
    demo_query_dumper_commission
    demo_query_dumper_position
)

DEMO_bridge=(
    demo_bridge_marketdata
    demo_bridge_regression_feed
)

DEMO_pricer=(
    demo_cond_trader
    demo_model_dumper
    demo_pricerx_callback
    demo_td_console_orders
    demo_regression_construct
    demo_pricer_order_handler
    demo_place_order
    demo_strategy_dry_run
)

# Ordered run list for GROUP=core (setup-friendly).
DEMO_core=(
    demo_list_signals_conf
    demo_generate_replay_sample
    demo_verify_replay_sample
    demo_tick_replay_dump
    demo_signal_factor_print
    demo_signal_local_sub
    demo_signal_single_factor
    demo_bar_factor
    demo_dump_market_update
    demo_print_market_update_factors
    demo_query_dumper_commission
    demo_query_dumper_position
    demo_bridge_marketdata
    demo_bridge_regression_feed
    demo_cond_trader
    demo_model_dumper
    demo_pricerx_callback
    demo_td_console_orders
    demo_regression_construct
    demo_pricer_order_handler
    demo_place_order
    demo_strategy_dry_run
    demo_historical_tick_replay
    demo_market_update_backtest
    demo_live_trading_system
)

usage() {
    cat <<'EOF'
Usage: bash scripts/run-cpp-demos.sh [group]

Groups:
  core        all 25 offline demos (default)
  backtest    3 factor / regression demos (quick smoke)
  replay      tick / market_update generate & dump
  signal      Signal Server + conf browse
  query       query_dumper mock Td
  bridge      bridge backtest helpers
  pricer      cond_trader, order_handler, dry-run, …
  middleware  AMQP / ZMQ server+client pairs (when built)
  ctp         demo_ctp_live dry-run strategy (when built + config)
  all         core + middleware + ctp (best effort)
  list        print demo names per group

Env: PLOUTUS_CPP_DEMO_GROUP, PLOUTUS_TRADING_DAY, PLOUTUS_CONTRACT,
     PLOUTUS_CONFIG_DIR, PLOUTUS_REPLAY_DIR, BUILD_DIR
EOF
}

list_groups() {
    echo "Groups and demos (offline total: ${#DEMO_core[@]}):"
    for g in backtest replay signal query bridge pricer core; do
        eval "local arr=(\"\${DEMO_${g}[@]}\")"
        echo ""
        echo "  ${g} (${#arr[@]}):"
        printf '    %s\n' "${arr[@]}"
    done
    echo ""
    echo "  middleware (conditional): demo_amqsvr demo_amqmd demo_zmqsvr demo_zmqmd"
    echo "  ctp (conditional): demo_ctp_live --strategy (PLOUTUS_DEMO_DRY_RUN=1)"
}

ensure_build() {
    if [[ ! -x "${DEMO_DIR}/demo_historical_tick_replay" ]]; then
        echo "Building with PLOUTUS_BUILD_CPP_EXAMPLES=ON ..."
        BUILD_DIR="${BUILD_DIR}" bash scripts/build-replay.sh
    fi
}

ensure_tick_replay() {
    local tick="${PLOUTUS_REPLAY_DIR}/rb${PLOUTUS_TRADING_DAY}.new"
    if [[ ! -f "${tick}" ]]; then
        echo "Generating sample tick replay (${PLOUTUS_CONTRACT} ${PLOUTUS_TRADING_DAY}) ..."
        bash scripts/run-ploutus.sh python2 -c "
import os, sys
sys.path.insert(0, 'src/examples/python')
import ploutus_env
ploutus_env.setup()
import generate_replay_sample as g
g.CONTRACT = os.environ.get('PLOUTUS_CONTRACT', 'rb1705')
g.TRADINGDAY = os.environ.get('PLOUTUS_TRADING_DAY', '20161111')
g.write_replay(os.path.join(ploutus_env.replay_dir(), 'rb' + g.TRADINGDAY + '.new'), 200, 3200.0)
"
    fi
    # demo_pricerx_callback defaults to replay_dir/20161111.new (legacy path).
    local legacy="${PLOUTUS_REPLAY_DIR}/20161111.new"
    if [[ "${PLOUTUS_TRADING_DAY}" == "20161111" && ! -e "${legacy}" && -f "${tick}" ]]; then
        ln -sf "rb${PLOUTUS_TRADING_DAY}.new" "${legacy}"
    fi
}

ensure_market_update() {
    local mu="${PLOUTUS_REPLAY_DIR}/${PLOUTUS_TRADING_DAY}.market_update"
    if [[ ! -f "${mu}" ]]; then
        echo "Recording market_update (${PLOUTUS_TRADING_DAY}) ..."
        if [[ -x "${DEMO_DIR}/demo_dump_market_update" ]]; then
            (cd "${ROOT}" && "${DEMO_DIR}/demo_dump_market_update")
        else
            bash scripts/run-ploutus.sh python2 src/examples/python/dump_market_update.py
        fi
    fi
}

demo_exists() {
    [[ -x "${DEMO_DIR}/$1" ]]
}

run_demo() {
    local name="$1"
    if ! demo_exists "${name}"; then
        echo ">>> SKIP ${name} (not built in ${DEMO_DIR})"
        return 0
    fi
    echo ""
    echo ">>> ${name}"
    (cd "${ROOT}" && bash scripts/run-ploutus.sh "${DEMO_DIR}/${name}")
}

run_demo_list() {
    local demos_var="$1"
    eval "local demos=(\"\${${demos_var}[@]}\")"
    local need_mu=0
    for d in "${demos[@]}"; do
        case "${d}" in
            demo_market_update_backtest|demo_print_market_update_factors)
                need_mu=1
                ;;
        esac
    done
    ensure_tick_replay
    [[ "${need_mu}" -eq 1 ]] && ensure_market_update
    local i=0
    local total="${#demos[@]}"
    for d in "${demos[@]}"; do
        i=$((i + 1))
        echo ""
        echo "=== [${i}/${total}] ${d} ==="
        run_demo "${d}"
    done
}

run_middleware_zmq() {
    if ! demo_exists demo_zmqsvr || ! demo_exists demo_zmqmd; then
        echo ">>> SKIP ZMQ demos (rebuild with -DPLOUTUS_BUILD_ZMQ=ON)"
        return 0
    fi
    echo ""
    echo ">>> ZMQ smoke (demo_zmqsvr + demo_zmqmd, bounded)"
    local pub="${PLOUTUS_ZMQ_PUB_ADDR:-ipc://${ROOT}/build/ploutus/zmq_pub_smoke}"
    local svr="${PLOUTUS_ZMQ_SVR_ADDR:-ipc://${ROOT}/build/ploutus/zmq_svr_smoke}"
    export PLOUTUS_ZMQ_PUB_ADDR="${pub}"
    export PLOUTUS_ZMQ_SVR_ADDR="${svr}"
    export PLOUTUS_REPLAY_PASSES=1
    export PLOUTUS_STATUS_INTERVAL=120
    (cd "${ROOT}" && "${DEMO_DIR}/demo_zmqsvr") &
    local svr_pid=$!
    sleep 2
    set +e
    timeout 25 env PLOUTUS_ZMQ_CONNECT_DELAY=1 PLOUTUS_STATUS_INTERVAL=5 \
        "${DEMO_DIR}/demo_zmqmd"
    local rc=$?
    set -e
    kill "${svr_pid}" 2>/dev/null || true
    wait "${svr_pid}" 2>/dev/null || true
    if [[ "${rc}" -eq 124 ]]; then
        echo ">>> demo_zmqmd stopped after timeout (expected for smoke)"
        rc=0
    fi
    return "${rc}"
}

run_middleware_amqp() {
    if ! demo_exists demo_amqsvr || ! demo_exists demo_amqmd; then
        echo ">>> SKIP AMQP demos (rebuild with -DPLOUTUS_BUILD_AMQP=ON)"
        return 0
    fi
    if ! (echo >/dev/tcp/127.0.0.1/5672) 2>/dev/null; then
        echo ">>> SKIP AMQP demos (no broker on localhost:5672)"
        return 0
    fi
    echo ""
    echo ">>> AMQP smoke (demo_amqsvr + demo_amqmd, bounded)"
    export PLOUTUS_REPLAY_PASSES=1
    export PLOUTUS_STATUS_INTERVAL=120
    (cd "${ROOT}" && "${DEMO_DIR}/demo_amqsvr") &
    local svr_pid=$!
    sleep 2
    set +e
    timeout 25 env PLOUTUS_STATUS_INTERVAL=5 "${DEMO_DIR}/demo_amqmd"
    local rc=$?
    set -e
    kill "${svr_pid}" 2>/dev/null || true
    wait "${svr_pid}" 2>/dev/null || true
    if [[ "${rc}" -eq 124 ]]; then
        echo ">>> demo_amqmd stopped after timeout (expected for smoke)"
        rc=0
    fi
    return "${rc}"
}

run_middleware() {
    run_middleware_zmq
    run_middleware_amqp
}

run_ctp_dry_run() {
    if ! demo_exists demo_ctp_live; then
        echo ">>> SKIP demo_ctp_live (rebuild with PLOUTUS_BUILD_CTP=ON)"
        return 0
    fi
    echo ""
    echo ">>> demo_ctp_live --strategy (PLOUTUS_DEMO_DRY_RUN=1)"
    set +e
    timeout 30 env PLOUTUS_DEMO_DRY_RUN=1 PLOUTUS_RUN_SECONDS=10 \
        "${DEMO_DIR}/demo_ctp_live" --strategy
    local rc=$?
    set -e
    if [[ "${rc}" -eq 1 ]]; then
        echo ">>> SKIP demo_ctp_live (CTP config missing; set PLOUTUS_CTP_CONFIG)"
        return 0
    fi
    if [[ "${rc}" -eq 124 ]]; then
        echo ">>> demo_ctp_live stopped after timeout (expected for smoke)"
        return 0
    fi
    return "${rc}"
}

case "${GROUP}" in
    -h|--help|help)
        usage
        exit 0
        ;;
    list)
        list_groups
        exit 0
        ;;
    backtest|replay|signal|query|bridge|pricer|core)
        ensure_build
        run_demo_list "DEMO_${GROUP}"
        ;;
    middleware)
        ensure_build
        ensure_tick_replay
        run_middleware
        ;;
    ctp)
        ensure_build
        run_ctp_dry_run
        ;;
    all)
        ensure_build
        run_demo_list DEMO_core
        run_middleware
        run_ctp_dry_run
        ;;
    *)
        echo "Unknown group: ${GROUP}" >&2
        usage >&2
        exit 1
        ;;
esac

echo ""
echo "Done (group=${GROUP})."
