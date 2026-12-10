#!/usr/bin/env bash
# OnlineRpg v2.1 快速构建与一键演示/冒烟脚本 (Linux / macOS)

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT_DIR"

GAME_PORT="${1:-8888}"
WEB_PORT="${2:-8080}"
DB_PATH="${3:-data/demo.db}"

echo "=========================================="
echo "  OnlineRpg v2.1 快速启动与验证"
echo "=========================================="

if [ ! -x "./build/bin/server" ] || [ ! -x "./build/bin/unit_tests" ]; then
    echo "[1/3] 编译 Release 版本..."
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
else
    echo "[1/3] 检测到已编译二进制，跳过构建。"
fi

echo "[2/3] 运行 C++ 单元测试..."
ctest --test-dir build --output-on-failure

echo "[3/3] 启动 OnlineRpg 服务端..."
mkdir -p "$(dirname "$DB_PATH")"
./build/bin/server "$GAME_PORT" "$DB_PATH" "$WEB_PORT" &
SERVER_PID=$!

cleanup() {
    echo ""
    echo "正在优雅关闭服务端 (PID: $SERVER_PID)..."
    kill -TERM "$SERVER_PID" 2>/dev/null || true
    wait "$SERVER_PID" 2>/dev/null || true
}
trap cleanup INT TERM EXIT

sleep 1

if command -v curl >/dev/null 2>&1; then
    HTTP_CODE="$(curl -s -o /dev/null -w '%{http_code}' "http://127.0.0.1:${WEB_PORT}/" || echo "000")"
    if [ "$HTTP_CODE" = "200" ]; then
        echo "✅ Web 网关健康检查通过 (HTTP 200)"
    else
        echo "⚠️ Web 网关返回状态码: $HTTP_CODE"
    fi
fi

echo ""
echo "🎮 服务已就绪："
echo "   - Web 网页端 : http://127.0.0.1:${WEB_PORT}"
echo "   - 终端客户端 : ./build/bin/client 127.0.0.1 ${GAME_PORT}"
echo "   - 按 Ctrl+C 停止服务器"
echo ""

wait "$SERVER_PID"
