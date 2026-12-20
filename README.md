## Тести

### Всі

    $ ./build_all.sh
    $ ./test_all.sh

### Один

    $ cmake --build _build --target pan_tilt_control_test
    $ ./_bin/pan_tilt_control_test

### Один в CTest-режимі

    $ ctest --test-dir _build -R '^pan_tilt_control_test$' --output-on-failure
