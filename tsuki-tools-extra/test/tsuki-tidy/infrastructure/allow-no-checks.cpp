// RUN: not tsuki-tidy %s -checks='-*'
// RUN: tsuki-tidy %s -checks='-*' --allow-no-checks -- | count 0
