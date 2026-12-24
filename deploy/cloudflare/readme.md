# Product domain

[**qenterra.com/morph/**](https://qenterra.com/morph/) serves the published [GitHub Pages site](https://qenterra.github.io/morph/) through a dedicated Cloudflare Worker. Website changes still deploy through the existing GitHub Pages workflow. The domain does not contain a second copy of the site.

- `qenterra.com/morph` redirects to the same domain with a trailing slash so relative asset links work.
- `qenterra.com/morph/*` serves only that project’s published files. The Worker accepts GET and HEAD; it does not forward uploads, cookies, authorization headers or query strings upstream.
- This router does not host recordings or proxy external media. The website’s Content Security Policy remains in force. The Worker fetches assets directly from the Pages CDN rather than caching a second copy, including when a file did not exist in an earlier release. Mutable HTML, scripts, styles and SVGs revalidate in the browser; successful images and fonts retain the origin’s caching policy. The separate `workers.dev` and preview URLs are disabled.

Run `node --test deploy/cloudflare/worker.test.mjs` with Node 22 or newer. From this directory, an authorized maintainer can deploy the Worker with `wrangler deploy --config wrangler.jsonc`. Do not add a CNAME, point the apex to Pages, or replace a route for another product.

After deploying, check that `https://qenterra.com/morph` ends at `https://qenterra.com/morph/` and that the page, stylesheet and instrument assets load over HTTPS. To roll back a code change, restore the previous Worker version. To remove the custom route entirely, detach **only** the two Morph routes above; the GitHub Pages origin remains available.
