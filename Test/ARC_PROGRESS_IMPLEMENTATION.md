# 150° 环状渐变进度条实现说明

这是一款紧凑型的 150° 环状进度条，适合放在单行数据、Excel 风格列表或小型仪表盘中。

## 视觉要求

- 圆弧总角度：150°。
- 圆弧两端为较窄的红色警示区。
- 红色向内经过橙色、黄色，最后渐变到中间绿色安全区。
- 渐变左右对称：红 → 黄 → 绿 → 黄 → 红。
- 整条彩色圆弧始终显示，进度由白色长条指针表示。
- 白色指针覆盖圆弧带，并围绕圆心旋转。
- 推荐组件宽度约 320～360px，高度约 150～180px。

## 核心思路

1. 使用 SVG 的圆弧路径绘制 150° 环带。
2. 使用左右对称的 `linearGradient` 生成连续颜色。
3. 白色指针初始竖直向上，旋转中心设置为圆弧圆心。
4. 将 0～100 的进度线性映射到 150°：

```text
指针目标角度 = 起始角度 + 150 × progress / 100
CSS旋转角度 = 指针目标角度 - 270
```

其中 `270°` 表示 SVG 中竖直向上的初始方向。

## 可直接运行的完整核心源码

将下面代码保存为 `arc-progress.html`，直接在浏览器中打开即可。拖动底部滑块可以查看白色指针转动效果。

```html
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1" />
  <title>150° 环状渐变进度条</title>
  <style>
    * {
      box-sizing: border-box;
    }

    body {
      min-height: 100vh;
      display: grid;
      place-items: center;
      margin: 0;
      background: #f5f6f8;
      font-family: Inter, system-ui, -apple-system, "Segoe UI", sans-serif;
    }

    .arc-progress {
      width: min(360px, calc(100vw - 24px));
      padding: 10px 18px 13px;
      overflow: hidden;
      border: 1px solid rgba(255, 255, 255, 0.09);
      border-radius: 18px;
      background:
        radial-gradient(circle at 50% 74%, rgba(67, 102, 255, 0.12), transparent 41%),
        linear-gradient(145deg, #151722 0%, #0b0d14 100%);
      box-shadow:
        0 18px 50px rgba(0, 0, 0, 0.22),
        inset 0 1px 0 rgba(255, 255, 255, 0.05);
    }

    .arc-progress__gauge {
      display: block;
      width: 100%;
      height: 132px;
      overflow: visible;
    }

    .arc-progress__band,
    .arc-progress__glow {
      fill: none;
      stroke: url(#arc-spectrum);
      stroke-width: 17;
      stroke-linecap: round;
    }

    .arc-progress__glow {
      opacity: 0.35;
      filter: url(#arc-glow);
    }

    .arc-progress__indicator {
      transform-origin: 160px 116px;
      transition: transform 220ms cubic-bezier(.2, .8, .2, 1);
    }

    .arc-progress__indicator line {
      stroke: #fff;
      stroke-width: 6;
      stroke-linecap: round;
    }

    .arc-progress__value {
      fill: #fff;
      font-size: 22px;
      font-weight: 700;
      letter-spacing: -0.5px;
    }

    .arc-progress__label {
      fill: rgba(255, 255, 255, 0.36);
      font-size: 7px;
      font-weight: 600;
      letter-spacing: 2.4px;
    }

    .arc-progress__control {
      display: flex;
      justify-content: center;
      margin-top: -2px;
    }

    .arc-progress__range {
      width: 184px;
      height: 16px;
      margin: 0;
      appearance: none;
      background: transparent;
      cursor: pointer;
    }

    .arc-progress__range::-webkit-slider-runnable-track {
      height: 3px;
      border-radius: 999px;
      background: rgba(255, 255, 255, 0.13);
    }

    .arc-progress__range::-webkit-slider-thumb {
      width: 13px;
      height: 13px;
      margin-top: -5px;
      appearance: none;
      border: 2px solid #fff;
      border-radius: 50%;
      background: #fff;
      box-shadow: 0 0 0 4px rgba(255, 255, 255, 0.12);
    }
  </style>
</head>
<body>
  <div class="arc-progress" id="arc-progress">
    <svg
      class="arc-progress__gauge"
      viewBox="0 0 320 132"
      role="img"
      aria-label="150度环状渐变进度条"
    >
      <defs>
        <!-- 红色区域只占两端较窄范围，颜色左右对称。 -->
        <linearGradient id="arc-spectrum" x1="0" y1="0" x2="1" y2="0">
          <stop offset="0%" stop-color="#ff314f" />
          <stop offset="5%" stop-color="#ff314f" />
          <stop offset="11%" stop-color="#ff8246" />
          <stop offset="18%" stop-color="#ffd43b" />
          <stop offset="40%" stop-color="#34df7b" />
          <stop offset="50%" stop-color="#18c96b" />
          <stop offset="60%" stop-color="#34df7b" />
          <stop offset="82%" stop-color="#ffd43b" />
          <stop offset="89%" stop-color="#ff8246" />
          <stop offset="95%" stop-color="#ff314f" />
          <stop offset="100%" stop-color="#ff314f" />
        </linearGradient>

        <filter id="arc-glow" x="-30%" y="-60%" width="160%" height="220%">
          <feGaussianBlur stdDeviation="4" />
        </filter>

        <filter
          id="indicator-glow"
          filterUnits="userSpaceOnUse"
          x="0"
          y="0"
          width="320"
          height="132"
        >
          <feGaussianBlur stdDeviation="3" result="blur" />
          <feMerge>
            <feMergeNode in="blur" />
            <feMergeNode in="SourceGraphic" />
          </feMerge>
        </filter>
      </defs>

      <path class="arc-progress__glow" />
      <path class="arc-progress__band" />

      <!-- 指针初始竖直向上，旋转中心在圆心 (160, 116)。 -->
      <g class="arc-progress__indicator" filter="url(#indicator-glow)">
        <line x1="160" y1="16" x2="160" y2="45" />
      </g>

      <text class="arc-progress__value" x="160" y="105" text-anchor="middle">
        68%
      </text>
      <text class="arc-progress__label" x="160" y="123" text-anchor="middle">
        PROGRESS
      </text>
    </svg>

    <div class="arc-progress__control">
      <input
        class="arc-progress__range"
        type="range"
        min="0"
        max="100"
        value="68"
        aria-label="调整进度"
      />
    </div>
  </div>

  <script>
    (() => {
      const root = document.getElementById('arc-progress');
      const band = root.querySelector('.arc-progress__band');
      const glow = root.querySelector('.arc-progress__glow');
      const indicator = root.querySelector('.arc-progress__indicator');
      const valueText = root.querySelector('.arc-progress__value');
      const range = root.querySelector('.arc-progress__range');

      const centerX = 160;
      const centerY = 116;
      const radius = 86;
      const startAngle = 195;
      const sweepAngle = 150;

      function polarPoint(angle) {
        const radians = angle * Math.PI / 180;
        return {
          x: centerX + radius * Math.cos(radians),
          y: centerY + radius * Math.sin(radians)
        };
      }

      const start = polarPoint(startAngle);
      const end = polarPoint(startAngle + sweepAngle);
      const arcPath = [
        `M ${start.x.toFixed(2)} ${start.y.toFixed(2)}`,
        `A ${radius} ${radius} 0 0 1 ${end.x.toFixed(2)} ${end.y.toFixed(2)}`
      ].join(' ');

      band.setAttribute('d', arcPath);
      glow.setAttribute('d', arcPath);

      function setProgress(rawProgress) {
        const progress = Math.max(0, Math.min(100, Number(rawProgress) || 0));
        const targetAngle = startAngle + sweepAngle * progress / 100;
        const rotation = targetAngle - 270;

        valueText.textContent = `${Math.round(progress)}%`;
        indicator.style.transform = `rotate(${rotation}deg)`;
        range.value = String(progress);
        range.setAttribute('aria-valuetext', `${Math.round(progress)}%`);
      }

      range.addEventListener('input', () => setProgress(range.value));

      // 对外暴露更新接口，业务代码可调用：arcGauge.setProgress(75)
      window.arcGauge = { setProgress };
      setProgress(range.value);
    })();
  </script>
</body>
</html>
```

## 在业务中更新进度

初始化完成后可以直接调用：

```js
window.arcGauge.setProgress(75);
```

如果进度来自接口：

```js
fetch('/api/progress')
  .then(response => response.json())
  .then(data => window.arcGauge.setProgress(data.progress));
```

## 复现时必须保留的参数

| 参数 | 数值 | 用途 |
|---|---:|---|
| SVG `viewBox` | `0 0 320 132` | 组件内部坐标系 |
| 圆心 | `(160, 116)` | 圆弧与指针旋转中心 |
| 半径 | `86` | 圆弧半径 |
| 起始角度 | `195°` | 左侧起点 |
| 扫过角度 | `150°` | 圆弧总角度 |
| 圆弧宽度 | `17` | 彩色环带粗细 |
| 指针宽度 | `6` | 白色长条粗细 |
| 指针端点 | `(160,16)` 到 `(160,45)` | 白色指针长度 |

## 常见修改

- 让红色区域更窄：减小 `5%` 和 `95%` 附近纯红色停留范围。
- 让绿色区域更宽：把绿色节点从 `40%/60%` 向两边扩展。
- 缩小组件：调整 `.arc-progress` 的宽度即可，SVG 会等比缩放。
- 隐藏测试滑块：删除 `.arc-progress__control`，业务中只调用 `setProgress()`。
- 隐藏数字：删除两个 `<text>` 节点，并移除 `valueText` 相关代码。

## 给另一个 Codex 的简短提示词

```text
请根据 ARC_PROGRESS_IMPLEMENTATION.md 复现一个紧凑型 150° SVG 环状进度条。
整条圆弧保持显示，颜色左右对称为红→黄→绿→黄→红，两端红色区域较窄。
进度由覆盖圆弧的白色长条指针表示，指针必须围绕圆心旋转。
保留 setProgress(0~100) 接口，并适配现有项目的组件框架和样式体系。
```
