# SINTEZ — бесплатный синтезатор для Windows, macOS и Linux

**Плагин VST3 и CLAP для Windows, macOS и Linux. На Mac также доступен Audio Unit (AU).** Играйте на встроенном пресете Aurora Keys или открывайте свои банки Spire без установки Spire. Настройте бас, лид или пэд, запишите партию по MIDI и сохраните звук вместе с проектом.

**Скачать SINTEZ 1.0.0** · [Windows x64](https://github.com/vsemirniy/sintez/releases/download/v1.0.0/SINTEZ-1.0.0-Windows-x64-Setup.exe) · [Mac Intel и Apple Silicon](https://github.com/vsemirniy/sintez/releases/download/v1.0.0/SINTEZ-1.0.0-macOS-Universal.pkg) · [Ubuntu / Debian](https://github.com/vsemirniy/sintez/releases/download/v1.0.0/sintez-plugins_1.0.0-1_amd64.deb) · [Linux x86-64](https://github.com/vsemirniy/sintez/releases/download/v1.0.0/SINTEZ-1.0.0-Linux-x86_64.tar.gz)

[Установка](#установка) · [Описание версии и контрольные суммы](https://github.com/vsemirniy/sintez/releases/tag/v1.0.0) · [English](README.md)

![Синтезатор SINTEZ с пресетом Aurora Keys, осциллятором, фильтрами, модуляцией и клавиатурой](assets/sintez-aurora-keys.png)

## Установка

Закройте музыкальную программу и выберите один установщик для своей системы.

| Система | Форматы | Как установить |
| --- | --- | --- |
| Windows x64 | VST3, CLAP | Запустите EXE и выберите форматы. Для интерфейса нужен Microsoft Edge WebView2 Runtime. |
| macOS 12 и новее, Intel и Apple Silicon | AU, VST3, CLAP | Откройте универсальный PKG. Для Logic Pro выберите Audio Unit. |
| Ubuntu или Debian, amd64 | VST3, CLAP | Установите DEB через менеджер пакетов. |
| Другие дистрибутивы Linux, x86-64 | VST3, CLAP | Распакуйте архив целиком и выполните `./install.sh` без sudo. Для удаления сохраните `uninstall.sh`. |

В Linux нужны glibc 2.31 или новее, X11 либо XWayland и WebKitGTK 4.1 или 4.0.

Установщики для Windows и Mac без подписи издателя. Пакет для Mac не проходил нотарификацию Apple. Система может показать предупреждение или заблокировать установку. Все три формата прошли тесты на Mac с процессором Intel. На Windows, Linux и Apple Silicon проверены архитектура и состав пакетов. Проверка в музыкальных программах на этих системах ещё впереди.

## Как сыграть первую партию

1. Запустите музыкальную программу, обновите список плагинов и добавьте **SINTEZ** на инструментальную дорожку.
2. Нажмите на название пресета, выберите **Aurora Keys** и сыграйте на экранной или MIDI-клавиатуре.
3. Зажмите аккорд и покрутите **Bright** и **Space**. Движение ручек можно записать с помощью автоматизации. Для неё доступны 144 параметра. При открытии проекта SINTEZ восстановит звук.

## Как открыть пресеты Spire без Spire

SINTEZ — бесплатная альтернатива Spire для игры и редактирования совместимых пресетов. В библиотеке нажмите **Open bank**, откройте свой файл и выберите звук. Синтезатор генерирует каждую ноту в реальном времени.

| Действие | Форматы |
| --- | --- |
| Открыть пресет или банк | SWZIP, SBF, SPF, FXP, FXB, AU Preset |
| Сохранить отдельный пресет через **Save copy** | FXP, AU Preset |

Сторонние банки в комплект не входят. Некоторые пресеты могут звучать иначе или не открываться. [Подробнее о совместимости](BUILD.md#preset-compatibility) · [Сообщить об ошибке](https://github.com/vsemirniy/sintez/issues). Не прикладывайте коммерческие банки к публичным сообщениям.

## Открытый исходный код движка

[Движок на C++17](sintez.hpp) можно встроить в настольное приложение, мобильный инструмент или игру. В [архиве исходников](https://github.com/vsemirniy/sintez/archive/refs/heads/main.zip) также есть консольная утилита для редактирования пресетов и записи WAV и пример MIDI-проигрывателя. Для работы в музыкальной программе скачайте [готовый плагин](https://github.com/vsemirniy/sintez/releases/latest).

[Инструкция по сборке](BUILD.md) · [Интеграция движка](BUILD.md#embed-the-engine) · [Лицензия MIT](LICENSE)

SINTEZ — независимый проект, не связанный с Reveal Sound.
