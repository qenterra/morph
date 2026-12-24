# Repository settings

The canonical repository is [QenTerra/morph](https://github.com/QenTerra/morph). Release tags use `v` followed by the version in the root CMake project. The default development branch is `main`.

Bug reports and feature requests belong in Issues. Support, security and conduct routes are documented separately. The user guide lives in [this repository](readme.md), not a separate wiki.

The [product website](https://qenterra.com/morph/) is deployed through the Product website workflow from protected `main` to GitHub Pages. A [dedicated Cloudflare route](../deploy/cloudflare/readme.md) serves the product under the custom domain without moving the domain’s root. Only the files beneath `website/` are deployed; native plug-in releases and tags are unchanged by site publication.
