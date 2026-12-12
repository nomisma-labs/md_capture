# md_capture

<!-- repo-description:begin -->
`md_capture` provides applications for collecting cryptocurrency market data and symbol
information for historical analysis and replay.
<!-- repo-description:end -->

[![CI][ci-badge]][ci]

## Key components

| Component | Purpose |
| --- | --- |
| [coinbase_md_capture][coinbase] | Captures Coinbase Exchange spot and Coinbase perpetual market data. |
| [crypto_com_md_capture][crypto-com] | Captures Crypto.com spot and perpetual swaps. |
| [deribit_md_capture][deribit] | Captures Deribit spot and perpetual futures. |
| [htx_md_capture][htx] | Captures HTX spot and linear perpetual swaps. |
| [okx_md_capture][okx] | Captures OKX spot and perpetual futures market data with configurable subscriptions and output. |

See the [documentation index][md-capture] for the reference design,
operating guides and improvement plans.

## Build

```bash
git submodule update --init --recursive
./bootstrap.sh ci # you can use dev, complete or other presets here
```

This performs a fresh build, tests and quality checks. For incremental builds and tests,
use `cmake --workflow --preset dev`. Other presets are described in the
[Presets section of the build guide][presets].

### Development shell and build in the published container

```bash
./tools/md_capture/dev_container.sh
# Inside the container, at /workspace:
./bootstrap.sh dev
```

The shell stays open after the build. Continue working there and type `exit` when done.

See [Development and CI][development] for Docker prerequisites,
interactive development and the GitHub build checks.

#### Run `okx_md_capture`
```
# Set config search folder for convenience
ubuntu@3cd950142a39:/workspace$ cd build/dev/config/
ubuntu@3cd950142a39:/workspace/build/dev/config$ cfg_set
/workspace/build/dev/config
ubuntu@3cd950142a39:/workspace/build/dev/config$ cd ..
ubuntu@3cd950142a39:/workspace/build/dev$ bin/okx_md_capture
Press CTRL-C after some time
## you can see data in the data folder:
ubuntu@3cd950142a39:/workspace/build/dev$ find data -name '*.dat.gz'
data/okx-spot-20261202-172235-123/20261202-17.dat.gz
```
With this working directory, the capture sessions are visible on the host under `md_capture/build/docker/dev/data/`.

## License

Project-owned code and documentation use the [Sustainable Use License 1.0][license]
and are source available. Copyright belongs to Alexey Tkachenko. The synchronized
build kit and any MIT exceptions listed in `project_license.json` retain their
[MIT notice][mit]; dependencies retain their own licenses.

[ci]: https://github.com/nomisma-labs/md_capture/actions/workflows/ci.yml
[ci-badge]: https://github.com/nomisma-labs/md_capture/actions/workflows/ci.yml/badge.svg?branch=master
[coinbase]: apps/coinbase/coinbase_md_capture/README.md
[crypto-com]: apps/crypto_com/crypto_com_md_capture/README.md
[deribit]: apps/deribit/deribit_md_capture/README.md
[htx]: apps/htx/htx_md_capture/README.md
[okx]: apps/okx/okx_md_capture/README.md
[md-capture]: docs/md_capture/README.md
[presets]: docs/kit/build.md#presets
[development]: docs/md_capture/development.md
[license]: LICENSE
[mit]: cmake/kit/LICENSE
