#!/usr/bin/perl
# csv2tsv.pl - turn a downloaded HSK word-list CSV into a Kiina deck (KIINA.TSV).
#
# Output line:   hanzi <TAB> numbered-pinyin <TAB> ascii-gloss
# Tone-marked pinyin is converted to numbers (ma1 ma2 ma3 ma4, u-umlaut -> v).
# The gloss is reduced to plain ASCII and truncated.
#
# Usage:
#   perl csv2tsv.pl [options] input.csv > KIINA.TSV
#   perl csv2tsv.pl [options] < input.csv > KIINA.TSV
#
# Options (all have sane defaults):
#   --sep=,          field separator; use  --sep=tab  for a TSV input
#   --han=0          0-based column of the simplified hanzi
#   --pin=1          0-based column of the pinyin
#   --eng=2          0-based column of the english gloss
#   --skip=1         header rows to drop
#   --maxeng=70      truncate the gloss to N chars (at a word boundary)
#   --neutral        write a trailing 5 for neutral-tone syllables
#   --tone=auto      auto | mark | num   (auto: numbers if the field already has 1-5)
#   --minhan=1       require at least N CJK code points in the hanzi column
#
# Needs Perl 5.8+ ; no non-core modules.

use strict;
use warnings;

my %opt = (
    sep => ',', han => 0, pin => 1, eng => 2,
    skip => 1, maxeng => 70, neutral => 0, tone => 'auto', minhan => 1,
);
my @files;
for my $a (@ARGV) {
    if    ($a =~ /^--([a-z]+)=(.*)$/) { $opt{$1} = $2; }
    elsif ($a eq '--neutral')         { $opt{neutral} = 1; }
    elsif ($a =~ /^--/)               { die "unknown option: $a\n"; }
    else                              { push @files, $a; }
}
my $SEP = ($opt{sep} eq 'tab' || $opt{sep} eq '\t') ? "\t" : $opt{sep};

# tone-marked vowel -> [ascii base, tone digit (0 = none/plain u-umlaut)]
my %TONE = (
    0x0101=>['a',1],0x00E1=>['a',2],0x01CE=>['a',3],0x00E0=>['a',4],
    0x0113=>['e',1],0x00E9=>['e',2],0x011B=>['e',3],0x00E8=>['e',4],
    0x012B=>['i',1],0x00ED=>['i',2],0x01D0=>['i',3],0x00EC=>['i',4],
    0x014D=>['o',1],0x00F3=>['o',2],0x01D2=>['o',3],0x00F2=>['o',4],
    0x016B=>['u',1],0x00FA=>['u',2],0x01D4=>['u',3],0x00F9=>['u',4],
    0x01D6=>['v',1],0x01D8=>['v',2],0x01DA=>['v',3],0x01DC=>['v',4],0x00FC=>['v',0],
    0x0144=>['n',2],0x0148=>['n',3],
    0x0100=>['A',1],0x00C1=>['A',2],0x01CD=>['A',3],0x00C0=>['A',4],
    0x0112=>['E',1],0x00C9=>['E',2],0x011A=>['E',3],0x00C8=>['E',4],
    0x012A=>['I',1],0x00CD=>['I',2],0x01CF=>['I',3],0x00CC=>['I',4],
    0x014C=>['O',1],0x00D3=>['O',2],0x01D1=>['O',3],0x00D2=>['O',4],
    0x016A=>['U',1],0x00DA=>['U',2],0x01D3=>['U',3],0x00D9=>['U',4],
    0x00DC=>['V',0],
);

sub utf8_decode {
    my ($bytes) = @_;
    my @b = unpack('C*', $bytes);
    my @cp;
    my ($i, $n) = (0, scalar @b);
    while ($i < $n) {
        my $c = $b[$i++];
        my ($cp, $extra);
        if    ($c < 0x80)          { $cp = $c;        $extra = 0; }
        elsif (($c & 0xE0) == 0xC0){ $cp = $c & 0x1F; $extra = 1; }
        elsif (($c & 0xF0) == 0xE0){ $cp = $c & 0x0F; $extra = 2; }
        elsif (($c & 0xF8) == 0xF0){ $cp = $c & 0x07; $extra = 3; }
        else                       { $cp = 0xFFFD;    $extra = 0; }
        while ($extra-- > 0) {
            last if $i >= $n;
            my $cc = $b[$i];
            last if ($cc & 0xC0) != 0x80;
            $cp = ($cp << 6) | ($cc & 0x3F);
            $i++;
        }
        push @cp, $cp;
    }
    return @cp;
}

# minimal CSV field splitter: handles "quoted" fields and "" escapes.
# assumption: no newlines inside quoted fields (we read line by line).
sub parse_csv {
    my ($line, $sep) = @_;
    my @f;
    while (1) {
        my $field;
        if ($line =~ /^"/) {
            $line =~ s/^"//;
            $field = '';
            while (1) {
                if ($line =~ s/^([^"]*)"//) {
                    $field .= $1;
                    if ($line =~ s/^"//) { $field .= '"'; next; }
                    last;
                }
                $field .= $line; $line = ''; last;
            }
            $line =~ s/^\Q$sep\E// or do { push @f, $field; last };
            push @f, $field;
        }
        else {
            if ($line =~ s/^([^\Q$sep\E]*)\Q$sep\E//) { push @f, $1; }
            else { push @f, $line; last; }
        }
    }
    return @f;
}

sub pinyin_to_numbers {
    my ($raw) = @_;
    my @cps = utf8_decode($raw);

    my $numbered = ($opt{tone} eq 'num')
        || ($opt{tone} eq 'auto' && $raw =~ /[A-Za-z][1-5]/);

    # flatten to ascii, remembering where tone marks sat
    my $ascii = '';
    my @marks;   # [pos_in_ascii, tone]
    for my $cp (@cps) {
        if (exists $TONE{$cp}) {
            my ($b, $t) = @{ $TONE{$cp} };
            push @marks, [ length($ascii), $t ] if $t >= 1 && $t <= 4;
            $ascii .= $b;
        }
        elsif ($cp == 0x27 || $cp == 0x2019) { $ascii .= "'"; }
        elsif ($cp >= 0x41 && $cp <= 0x5A)   { $ascii .= lc chr($cp); }
        elsif ($cp >= 0x61 && $cp <= 0x7A)   { $ascii .= chr($cp); }
        elsif ($cp >= 0x30 && $cp <= 0x39)   { $ascii .= chr($cp); }
        else                                 { $ascii .= ' '; }
    }

    if ($numbered) {
        $ascii =~ s/\s+/ /g;
        $ascii =~ s/^\s+|\s+$//g;
        return $ascii;
    }

    my $out = '';
    my ($i, $n) = (0, length $ascii);
    while ($i < $n) {
        if (substr($ascii, $i, 1) =~ /[a-z']/) {
            my $start = $i;
            $i++ while $i < $n && substr($ascii, $i, 1) =~ /[a-z']/;
            my $run  = substr($ascii, $start, $i - $start);
            my $tone = 0;
            for my $m (@marks) { $tone = $m->[1] if $m->[0] >= $start && $m->[0] < $i; }
            $out .= $run;
            $out .= $tone                          if $tone;
            $out .= '5' if !$tone && $opt{neutral} && $run =~ /[aeiouv]/;
        }
        else { $out .= ' '; $i++; }
    }
    $out =~ s/\s+/ /g;
    $out =~ s/^\s+|\s+$//g;
    return $out;
}

sub gloss_ascii {
    my ($raw) = @_;
    my $s = '';
    for my $cp (utf8_decode($raw)) {
        if    ($cp == 0x2018 || $cp == 0x2019) { $s .= "'"; }
        elsif ($cp == 0x201C || $cp == 0x201D) { $s .= '"'; }
        elsif ($cp == 0x2013 || $cp == 0x2014) { $s .= '-'; }
        elsif ($cp == 0x2026)                  { $s .= '...'; }
        elsif ($cp == 0x00A0)                  { $s .= ' '; }
        elsif ($cp >= 0x20 && $cp < 0x7F)      { $s .= chr($cp); }
        # else: dropped
    }
    $s =~ s/\s+/ /g;
    $s =~ s/^\s+|\s+$//g;
    if (length($s) > $opt{maxeng}) {
        $s = substr($s, 0, $opt{maxeng});
        $s =~ s/\s+\S*$//;
    }
    return $s;
}

sub count_cjk {
    my $k = 0;
    for my $cp (@_) {
        $k++ if ($cp >= 0x3400 && $cp <= 0x9FFF)
             || ($cp >= 0xF900 && $cp <= 0xFAFF)
             || ($cp >= 0x2E80 && $cp <= 0x2FDF);
    }
    return $k;
}

# ---- main ----
binmode(STDOUT);
print "# generated by csv2tsv.pl\n";

my @lines;
if (@files) {
    for my $fn (@files) {
        open(my $fh, '<', $fn) or die "cannot open $fn: $!\n";
        binmode($fh);
        push @lines, <$fh>;
        close($fh);
    }
}
else {
    binmode(STDIN);
    @lines = <STDIN>;
}

my ($row, $kept, $skipped) = (0, 0, 0);
for my $line (@lines) {
    $line =~ s/\r?\n$//;
    $row++;
    next if $row <= $opt{skip};
    next if $line eq '';

    my @col = parse_csv($line, $SEP);
    my $han = defined $col[$opt{han}] ? $col[$opt{han}] : '';
    my $pin = defined $col[$opt{pin}] ? $col[$opt{pin}] : '';
    my $eng = defined $col[$opt{eng}] ? $col[$opt{eng}] : '';

    $han =~ s/^\s+|\s+$//g;
    my @hcp = utf8_decode($han);
    if (count_cjk(@hcp) < $opt{minhan}) {
        $skipped++;
        next;
    }

    my $p = pinyin_to_numbers($pin);
    my $g = gloss_ascii($eng);

    print $han, "\t", $p, "\t", $g, "\n";
    $kept++;
}

print STDERR "csv2tsv: kept $kept, skipped $skipped\n";
