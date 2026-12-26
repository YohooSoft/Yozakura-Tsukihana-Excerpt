import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { createServer } from 'node:http';
import { createServer as createSecureServer } from 'node:https';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';

const secret = 'fake-key-for-test';
const model = 'private-model';
const tags = [
  { id: 0, tags: ['动物'], translation: 'The kitten sleeps by the window.' },
  { id: 1, tags: ['交通'], translation: 'A train passes through the tunnel.' },
];
const themes = [{ id: 0, theme: '动物' }, { id: 1, theme: '交通' }];
const answers = ['小猫', '窗边', JSON.stringify([...tags].reverse()), JSON.stringify([...themes].reverse())];

async function fixture(t, replies = answers, tls = null) {
  const requests = [];
  const handler = async (req, res) => {
    let raw = '';
    for await (const chunk of req) raw += chunk;
    const reply = replies[requests.length];
    requests.push({ path: req.url, headers: req.headers, body: JSON.parse(raw) });
    res.setHeader('Content-Type', 'application/json');
    if (typeof reply === 'function') return reply(res);
    res.end(JSON.stringify({ choices: [{ message: { content: reply } }] }));
  };
  const server = tls ? createSecureServer(tls, handler) : createServer(handler);
  server.listen(0, '127.0.0.1');
  await once(server, 'listening');
  t.after(() => server.close());
  const host = tls ? 'https://model.invalid' : 'http://127.0.0.1';
  const url = `${host}:${server.address().port}/v1`;

  async function run(code, env = {}, args = ['--live']) {
    const preload = tls ? ['--import', './loopback-dns.mjs'] : [];
    const child = spawn(process.execPath, [...preload, 'check.mjs', ...args], {
      cwd: import.meta.dirname, timeout: 10_000,
      env: {
        OPENAI_BASE_URL: url, OPENAI_MODEL: model, OPENAI_API_KEY: secret,
        OPENAI_LOG: 'debug', OPENAI_CUSTOM_HEADERS: 'X-Private: sensitive',
        OPENAI_ORG_ID: 'sensitive', OPENAI_PROJECT_ID: 'sensitive', ...env,
      },
    });
    let log = '';
    for (const stream of [child.stdout, child.stderr]) stream.on('data', data => { log += data; });
    const [status] = await once(child, 'close');
    assert.doesNotMatch(log, /fake-key-for-test|private-model|sensitive|127\.0\.0\.1|model\.invalid|窗边|小猫/);
    assert.equal(status, code, log);
    return log;
  }
  return { run, url, requests };
}

test('requires explicit opt-in, valid endpoint and model, HTTPS and key for remote', async t => {
  const { run, url, requests } = await fixture(t);
  await run(0, {}, []);
  await run(2, {}, ['--live', secret]);
  await run(2, { OPENAI_MODEL: '' });
  for (const address of ['', url + '?key=sensitive', url + '#sensitive', url.replace('://', '://a:b@'),
    'http://example.invalid/v1', 'https://example.invalid/v1']) {
    await run(2, { OPENAI_BASE_URL: address, OPENAI_API_KEY: address.startsWith('https:') ? '' : secret });
  }
  assert.equal(requests.length, 0);
});

test('remote HTTPS requires trust and a key, then sends all four requests to the test provider', async t => {
  const dir = mkdtempSync(join(tmpdir(), 'excerpt-tls-'));
  t.after(() => rmSync(dir, { recursive: true, force: true }));
  const cert = join(dir, 'cert.pem');
  const key = join(dir, 'key.pem');
  execFileSync('openssl', ['req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1',
    '-nodes', '-days', '1', '-subj', '/CN=model.invalid', '-addext', 'subjectAltName=DNS:model.invalid',
    '-out', cert, '-keyout', key], { stdio: 'pipe' });
  const { run, requests } = await fixture(t, answers, { cert: readFileSync(cert), key: readFileSync(key) });
  await run(2, { OPENAI_API_KEY: '' });
  await run(1); // The self-signed test certificate is not yet trusted.
  assert.equal(requests.length, 0);
  await run(0, { NODE_EXTRA_CA_CERTS: cert });
  assert.equal(requests.length, 4);
  for (const { path, headers, body } of requests) {
    assert.match(headers.host, /^model\.invalid:\d+$/);
    assert.equal(path, '/v1/chat/completions');
    assert.equal(headers.authorization, 'Bearer ' + secret);
    assert.equal(headers['x-private'], undefined);
    assert.equal(body.model, model);
  }
});

test('loopback without credentials, follow-up history and both batches', async t => {
  const { run, url, requests } = await fixture(t);
  const log = await run(0, { OPENAI_BASE_URL: url + '/chat/completions/', OPENAI_API_KEY: '' });
  assert.equal(requests.length, 4);
  assert.equal(log.match(/合格 2\/2/g)?.length, 2);
  for (const { path, headers, body } of requests) {
    assert.equal(path, '/v1/chat/completions');
    assert.equal(body.model, model);
    assert.equal(body.stream, false);
    for (const name of ['authorization', 'openai-organization', 'openai-project', 'x-private'])
      assert.equal(headers[name], undefined);
  }
  const history = requests[1].body.messages;
  assert.deepEqual(history.map(m => m.role), ['user', 'assistant', 'user']);
  assert.deepEqual(history[0], requests[0].body.messages[0]);
  assert.equal(history[1].content, answers[0]);
  for (const i of [2, 3]) {
    const rows = JSON.parse(requests[i].body.messages[1].content);
    assert.deepEqual(rows.map(r => r.id), [0, 1]);
    for (const row of rows) {
      assert.deepEqual(row.fields, i === 2 ? ['tags', 'translation'] : ['theme']);
      assert.equal(row.language, i === 2 ? '英语' : undefined);
    }
  }
});

test('no retries, redirects, error bodies, or key echo', async t => {
  const problems = [
    res => res.writeHead(307, { Location: '/sensitive' }).end('sensitive'),
    res => res.writeHead(503).end(JSON.stringify({ error: { message: 'sensitive ' + secret } })),
    res => res.end(JSON.stringify({ error: 'sensitive', choices: [{ message: { content: '小猫' } }] })),
    '小猫' + secret,
  ];
  for (const [index, problem] of problems.entries()) {
    const { run, requests } = await fixture(t, [problem]);
    const log = await run(1);
    assert.match(log, /首轮对话失败/);
    if (index === 1) assert.match(log, /HTTP 503/);
    assert.equal(requests.length, 1);
    assert.equal(requests[0].headers.authorization, 'Bearer ' + secret);
  }
});

test('rejects the wrong follow-up, invalid JSON, duplicate IDs and incorrect individual fields', async t => {
  for (const [index, answer, failure] of [
    [1, 'sensitive', /上下文追问失败/],
    [1, '它在沙发上，不在窗边。', /上下文追问失败/],
    [1, '窗边 ' + secret, /上下文追问失败/],
    [2, 'sensitive', /批量标签和英译失败/],
    [2, [tags[0], tags[0]], /#2 未通过/],
    [2, [{ ...tags[0], tags: ['animal'] }, tags[1]], /#1 未通过/],
    [2, [tags[0], { ...tags[1], translation: tags[0].translation }], /#2 未通过/],
    [3, [themes[0], { id: 1, theme: 'sensitive' }], /批量分类 #2 未通过/],
    [3, [{ id: 0, theme: '交通' }, { id: 1, theme: '动物' }], /批量分类 #1 未通过/],
  ]) {
    const replies = [...answers];
    replies[index] = Array.isArray(answer) ? JSON.stringify(answer) : answer;
    const { run, requests } = await fixture(t, replies);
    assert.match(await run(1), failure);
    assert.equal(requests.length, index + 1);
  }
});
