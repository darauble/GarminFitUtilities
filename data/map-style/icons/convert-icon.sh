#!/bin/bash
SVG_FILE=$1
PNG_FILE="${1%.*}.png"
convert -background none -density 300 -resize 16x16 $SVG_FILE $PNG_FILE

