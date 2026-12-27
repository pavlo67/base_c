## Приклади команд

### правило: *.FCBack -> remains (шаблон без "/" діє на будь-якій глибині піддерева)

    $ annex rule-add '*.FCBack' --kind remains

### зареєструвати всі *.mp4 у поточному каталозі й нижче

    $ annex add --pattern '*.mp4' --dry-run      # спершу подивитись список
    $ annex add --pattern '*.mp4' --tag source=dji

### лише в підкаталозі video/ і на будь-якій глибині під ним

    $ annex add --pattern 'video/**/*.mp4'