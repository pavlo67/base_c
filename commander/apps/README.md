# Commander applications

Applications of the apps-framework ([info.md](../../apps-framework/info.md)); components are in `../components`. The `Makefile` and the applications' `make_and_install` are copies of [the templates](../../apps-framework/_apps_template/README.md), which describe their use.

From `base`:

```sh
make -C commander/apps build APP=v
make -C commander/apps run APP=v ROOT=<absolute path for view>
make -C commander/apps test APP=v
make -C commander/apps install APP=v
make -C commander/apps watch APP=v
```

Build output is `_build/apps/<app>`, installation `_build/apps-install/<app>` with an executable symlink in `~/bin`.
