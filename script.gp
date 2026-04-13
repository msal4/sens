set terminal dumb size 140,30 ansi256
set datafile separator ","
set xdata time
set timefmt "%Y-%m-%dT%H:%M:%S"
set format x "%H:%M"
set xlabel "Time"
set key outside
set ylabel "CO₂ (ppm)"
set y2label "Temp (°C) / RH (%)"
set y2tics
set ytics nomirror

plot "sens.local.csv" using 1:2 with lines title "CO₂" axes x1y1, \
     "" using 1:3 with lines title "Temp" axes x1y2, \
     "" using 1:4 with lines title "RH"   axes x1y2
