// Preloaded only by the HTTPS test's child process. Keep TLS hostname checks
// intact and resolve the reserved test name entirely on the local machine.
import assert from 'node:assert/strict';
import dns from 'node:dns';

const lookup = dns.lookup;
dns.lookup = (host, ...options) => {
  assert.equal(host, 'model.invalid');
  return lookup('127.0.0.1', ...options);
};
