#!/bin/bash

# Copyright 2021 Johannes Marbach
#
# This file is part of furios-terminal, hereafter referred to as the program.
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see <https://www.gnu.org/licenses/>.



cd squeek2lvgl
pipenv install
pipenv run python squeek2lvgl.py \
    --input us.yaml --name "US English" \
    --input de.yaml --name "German" \
    --input es.yaml --name "Spanish" \
    --input fr.yaml --name "French" \
    --input fi.yaml --name "Finnish" \
    --input no.yaml --name "Norwegian" \
    --input tr.yaml --name "Turkish" \
    --input hu.yaml --name "Hungarian" \
    --input ru.yaml --name "Russian" \
    --input it.yaml --name "Italian" \
    --input pt.yaml --name "Portuguese" \
    --input br.yaml --name "Portuguese (Brazil)" \
    --input ro.yaml --name "Romanian" \
    --input ua.yaml --name "Ukrainian" \
    --input bg.yaml --name "Bulgarian" \
    --output .. \
    --surround-space-with-arrows \
    --shift-keycap '\xef\x8d\x9b'

# squeekboard has renamed keys and grown outline suffixes that squeek2lvgl does
# not know about. Left alone they end up printed on the keys themselves, which
# is how a shift key comes to say show_upper.
sed -i \
    -e 's/"show_upper"/SQ2LV_SYMBOL_SHIFT/g' \
    -e 's/"BackSpace-wide"/LV_SYMBOL_BACKSPACE/g' \
    -e 's/"space-fill"/" "/g' \
    -e 's/"\(.\)-large"/"\1"/g' \
    -e 's/"ß-subtle-highlight"/"ß"/g' \
    ../sq2lv_layouts.c

# Anything else of the same shape is a key nobody has looked at yet
if grep -qE '"[a-z_]{4,}"|-(wide|fill|large|altline|subtle-highlight)"' ../sq2lv_layouts.c; then
    echo "generated layouts still carry a key name squeek2lvgl did not translate" >&2
    grep -oE '"[a-z_]{4,}"|"[^"]*-(wide|fill|large|altline|subtle-highlight)"' ../sq2lv_layouts.c | sort -u >&2
    exit 1
fi
