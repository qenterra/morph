const domain = 'qenterra.com';
const origin = 'https://qenterra.github.io';
const prefix = '/morph/';
const fail = (status) => new Response(null, {status, headers: {'cache-control':'no-store'}});

export default {
  async fetch(request) {
    const url = new URL(request.url);
    if (url.hostname !== domain || !(url.pathname === '/morph' || url.pathname.startsWith(prefix))) return fail(404);
    if (!['GET','HEAD'].includes(request.method)) return new Response(null, {status:405, headers:{Allow:'GET, HEAD'}});
    if (url.protocol !== 'https:' || url.pathname === '/morph') {
      const canonical = new URL('https://' + domain);
      canonical.pathname = url.pathname === '/morph' ? prefix : url.pathname;
      canonical.search = url.search;
      return Response.redirect(canonical.href, 308);
    }
    const asset = new URL(origin);
    asset.pathname = url.pathname;
    const mutable = asset.pathname.endsWith('/') || /\.(?:html?|m?js|css|json|svg)$/i.test(asset.pathname);
    const headers = new Headers();
    for (const name of ['range', 'if-none-match', 'if-modified-since', 'if-range']) {
      const value = request.headers.get(name);
      if (value) headers.set(name, value);
    }
    try {
      const response = await fetch(asset.href, {method:request.method,headers,redirect:'manual',cache:'no-store'});
      if (response.status >= 300 && response.status < 400 && response.status !== 304) {
        const location = response.headers.get('location');
        if (!location) return fail(502);
        const destination = new URL(location,asset);
        if (destination.origin !== origin || !destination.pathname.startsWith(prefix) || destination.username || destination.password) return fail(502);
        return Response.redirect('https://' + domain + destination.pathname + destination.search, 308);
      }
      const result = new Response(response.body, response);
      result.headers.delete('set-cookie');
      if (mutable && response.ok) result.headers.set('cache-control','no-cache');
      if (response.status >= 400) result.headers.set('cache-control','no-store');
      return result;
    } catch { return fail(502); }
  }
};
