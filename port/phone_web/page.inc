R"BUZZ(<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
  <meta name="theme-color" content="#111026">
  <title>Buzz! Phone Buzzer</title>
  <link rel="icon" href="/favicon.svg" type="image/svg+xml">
  <link rel="stylesheet" href="/style.css">
  <script src="/controller.js" defer></script>
</head>
<body>
<main>
  <header><span class="wordmark">BUZZ<span>!</span></span>
    <label class="locale">
      <svg aria-hidden="true" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6">
        <circle cx="12" cy="12" r="10"/><ellipse cx="12" cy="12" rx="4.5" ry="10"/><path d="M2 12h20"/>
      </svg>
      <span id="locale-name" aria-hidden="true"></span>
      <select id="language" aria-label="Language"><option id="automatic" value=""></option></select>
    </label>
  </header>
  <div id="connection" role="status" aria-live="polite">Connecting to the game…</div>
  <section id="lobby" aria-labelledby="join-title">
    <h1 id="join-title" data-text="title">Your phone. Your buzzer.</h1>
    <p data-text="intro">Enter your name and get ready. When the game shows its player screen, press any button to join: the first to press take the free places. Keep this page open while you play.</p>
    <form id="join-form" novalidate>
      <label for="name" data-text="name">Your name</label><input id="name" maxlength="24" autocomplete="nickname" placeholder="Player name" required>
      <button id="join" data-text="join" class="primary" disabled>Get ready</button>
    </form>
    <p class="hint" data-text="restore">Already joined? Reopening this page restores your player, also after the game restarts. A sleeping phone keeps its place.</p>
  </section>
  <section id="controller" hidden aria-labelledby="identity">
    <div class="identity"><h1 id="identity"></h1><button id="pause" type="button" hidden>Ⅱ Menu</button><button id="screen" data-text="screen" type="button">Full screen</button></div>
    <p class="hint" data-text="hint" id="answer-hint">Look at the TV for questions. Press a color to answer.</p>
    <div id="buttons" role="group" aria-labelledby="answer-hint">
      <button class="buzzer red" data-bit="1"><span>BUZZ!</span><small data-text="red">RED</small></button>
      <button class="buzzer blue" data-bit="16"><b>1</b><span data-text="blue">BLUE</span></button>
      <button class="buzzer orange" data-bit="8"><b>2</b><span data-text="orange">ORANGE</span></button>
      <button class="buzzer green" data-bit="4"><b>3</b><span data-text="green">GREEN</span></button>
      <button class="buzzer yellow" data-bit="2"><b>4</b><span data-text="yellow">YELLOW</span></button>
    </div>
    <div id="remote" hidden>
      <p class="hint" id="nav-hint" data-text="navHint"></p>
      <div class="dpad" role="group" aria-labelledby="nav-hint">
        <button id="up" type="button">↑</button>
        <button id="left" type="button">←</button>
        <button id="accept" type="button">OK</button>
        <button id="right" type="button">→</button>
        <button id="down" type="button">↓</button>
        <button id="back" type="button" data-text="back"></button>
      </div>
    </div>
    <footer><span id="latency">Waiting for connection</span><button id="leave" data-text="leave" type="button">Leave player slot</button></footer>
  </section>
  <p id="message" role="alert"></p>
  <button id="retry" data-text="retry" class="primary" type="button" hidden>Reconnect</button>
  <p class="network-help" data-text="wifi">Same Wi-Fi as the game · No account or app needed<br>Bookmark this page: it works whenever the game runs with phone buzzers on.</p>
</main>
</body></html>)BUZZ"
