# SPDX-FileCopyrightText: 2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0

# Each example is built only when the modules it uses are, and runs as a test
# on the files in data/, so that it keeps compiling and working.

data = meson.current_source_dir() / 'data'

# name: [dependencies, test arguments]
examples = {
    'hello': [[pstring_dep], []],
    'codec': [[pstring_dep], ['enc', 'base64', data / 'languages.txt']],
}

if get_option('unicode_tables')
    examples += {
        'wordfreq': [[pstring_dep], ['-n', '5', data / 'languages.txt']],
    }
endif

if get_option('shell')
    examples += {'expand': [[pstring_dep], [data / 'words.txt']]}
endif

# The POSIX adapter includes <allocator.h>.
if get_option('pattern') and cc.has_header('regex.h')
    examples += {
        'grep': [
            [pstring_dep, allocator_dep],
            ['--color', '/f[a-z]+x/i', data / 'languages.txt'],
        ],
    }
endif

if get_option('serde')
    examples += {
        'config': [[pstring_serde_dep], [data / 'config.toml', 'json']],
        'query': [[pstring_serde_dep], [data / 'config.toml']],
    }
endif

if get_option('serde') and get_option('template')
    examples += {
        'render': [
            [pstring_template_dep],
            [data / 'page.html', data / 'config.toml'],
        ],
    }
endif

foreach name, example : examples
    exe = executable(
        name,
        sources: name + '.c',
        dependencies: example[0],
        install: false,
    )

    test(name, exe, args: example[1], suite: 'examples')

    # Reports every mistake in the file and fails.
    if name == 'config'
        test(
            'config-errors',
            exe,
            args: [data / 'broken.json'],
            should_fail: true,
            suite: 'examples',
        )
    endif
endforeach
