<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="color-scheme" content="light">
  <meta name="theme-color" content="#f4f0df">
  <title>{{TITLE}} · 联系车主</title>
  <style>
    :root {
      --paper: #f4f0df;
      --ink: #171713;
      --muted: #655f52;
      --accent: #f2552c;
      --line: rgba(23, 23, 19, .16);
      --shadow: 7px 7px 0 var(--ink);
    }

    * { box-sizing: border-box; }
    html { min-width: 320px; }
    body {
      min-height: 100svh;
      margin: 0;
      color: var(--ink);
      background-color: var(--paper);
      background-image: linear-gradient(var(--line) 1px, transparent 1px), linear-gradient(90deg, var(--line) 1px, transparent 1px);
      background-size: 24px 24px;
      font-family: "SFMono-Regular", "SF Mono", Menlo, Consolas, "PingFang SC", "Microsoft YaHei", monospace;
      -webkit-font-smoothing: antialiased;
    }

    main {
      width: min(calc(100% - 32px), 520px);
      margin-inline: auto;
      padding: clamp(32px, 8svh, 80px) 0 48px;
    }

    .skip-link { position: absolute; inset-block-start: -100%; inset-inline-start: 0; padding: 12px 16px; background: var(--ink); color: var(--paper); }
    .skip-link:focus { inset-block-start: 0; z-index: 2; }
    .status, .card, .note, footer { opacity: 0; transform: translateY(10px); animation: arrive .55s steps(5, end) forwards; }
    .status { display: inline-flex; align-items: center; min-height: 44px; gap: 10px; margin: 0 0 18px; padding: 0 14px; border: 2px solid var(--ink); background: var(--paper); font-size: 13px; letter-spacing: .08em; animation-delay: .05s; }
    .status-dot { width: 10px; height: 10px; background: var(--accent); box-shadow: 2px 2px 0 var(--ink); animation: breathe 1.8s steps(2, end) infinite; }
    .card { position: relative; overflow: hidden; border: 3px solid var(--ink); padding: clamp(24px, 7vw, 42px); background: var(--paper); box-shadow: var(--shadow); animation-delay: .12s; }
    .card::after { content: ""; position: absolute; inset: 0; pointer-events: none; background: linear-gradient(transparent 50%, rgba(23, 23, 19, .035) 50%); background-size: 100% 4px; }
    .eyebrow { display: flex; align-items: center; gap: 9px; margin: 0 0 18px; color: var(--accent); font-size: 12px; font-weight: 800; letter-spacing: .16em; }
    .eyebrow::before { content: ""; width: 16px; height: 4px; background: currentColor; }
    h1 { margin: 0; font-size: clamp(38px, 12vw, 64px); line-height: .98; letter-spacing: -.07em; }
    .apology { max-width: 20em; margin: 22px 0 30px; color: var(--muted); font-size: 16px; line-height: 1.75; }
    .contact + .contact { margin-top: 28px; padding-top: 28px; border-top: 2px dashed var(--line); }
    .label { display: block; margin-bottom: 8px; color: var(--muted); font-size: 13px; }
    .phone { display: block; margin-bottom: 14px; font-size: clamp(28px, 8.5vw, 42px); font-weight: 900; line-height: 1.1; letter-spacing: -.055em; font-variant-numeric: tabular-nums; white-space: nowrap; }
    .call { position: relative; z-index: 1; display: flex; min-height: 52px; align-items: center; justify-content: space-between; gap: 12px; border: 2px solid var(--ink); padding: 0 16px; color: var(--paper); background: var(--ink); box-shadow: 4px 4px 0 var(--accent); font-size: 15px; font-weight: 800; text-decoration: none; transition: transform .12s steps(2, end), box-shadow .12s steps(2, end); -webkit-tap-highlight-color: transparent; }
    .call::after { content: "→"; font-size: 22px; }
    .call:hover, .call:focus-visible { transform: translate(2px, 2px); box-shadow: 2px 2px 0 var(--accent); }
    .call:active { transform: translate(4px, 4px); box-shadow: 0 0 0 var(--accent); }
    .call:focus-visible { outline: 4px solid var(--accent); outline-offset: 4px; }
    .note { margin: 30px 4px 0; color: var(--muted); font-size: 14px; line-height: 1.8; animation-delay: .22s; }
    footer { display: flex; justify-content: space-between; gap: 16px; margin-top: 34px; color: var(--muted); font-size: 11px; letter-spacing: .04em; animation-delay: .3s; }
    .cursor::after { content: "_"; color: var(--accent); animation: cursor 1.2s steps(2, end) infinite; }
    @keyframes arrive { to { opacity: 1; transform: translateY(0); } }
    @keyframes breathe { 50% { opacity: .35; } }
    @keyframes cursor { 50% { opacity: 0; } }
    @media (max-width: 370px) { main { width: min(calc(100% - 24px), 520px); } .card { padding: 22px 18px; box-shadow: 5px 5px 0 var(--ink); } .phone { font-size: 27px; } footer { flex-direction: column; gap: 5px; } }
    @media (prefers-reduced-motion: reduce) { *, *::before, *::after { scroll-behavior: auto !important; animation-duration: .01ms !important; animation-iteration-count: 1 !important; transition-duration: .01ms !important; } }
    @media (prefers-contrast: more) { :root { --muted: #27241d; --line: rgba(23, 23, 19, .45); } }
  </style>
</head>
<body>
  <a class="skip-link" href="#main-content">跳到主要内容</a>
  <main id="main-content">
    <p class="status"><span class="status-dot" aria-hidden="true"></span>CAR OWNER · ONLINE</p>
    <section class="card" aria-labelledby="page-title">
      <p class="eyebrow">{{TITLE}} 联系卡</p>
      <h1 id="page-title">麻烦联系我</h1>
      <p class="apology">{{MESSAGE}}需要挪车时，请先拨打下面的号码。</p>
      <div class="contact">
        <span class="label">01 / 首选号码</span>
        <span class="phone" aria-label="首选电话号码 {{PRIMARY_FORMATTED}}">{{PRIMARY_FORMATTED}}</span>
        <a class="call" href="tel:{{PRIMARY_DIGITS}}">拨打首选号码</a>
      </div>
      <div class="contact">
        <span class="label">02 / 暂时没联系上时</span>
        <span class="phone" aria-label="备用电话号码 {{ALTERNATE_FORMATTED}}">{{ALTERNATE_FORMATTED}}</span>
        <a class="call" href="tel:{{ALTERNATE_DIGITS}}">拨打备用号码</a>
      </div>
    </section>
    <p class="note">谢谢您的理解，我看到来电后会尽快处理。</p>
    <footer><span class="cursor">PARKING_CARD</span><span>不收集访问数据</span></footer>
  </main>
</body>
</html>
