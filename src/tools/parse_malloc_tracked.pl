#!/usr/bin/perl

$filename = $ARGV[0];

undef(%allocs);
undef(%doublefree);

open(IN, "$filename") || die "cant open $filename: $!\n\n";
while($line = <IN>) {
	chomp($line);

	if ($line =~ /\*alloc/i || $line =~ /\*free/i) {
		($type, $address, $location) = split(/\s+/, $line);

		# add for alloc
		if ($type =~ /\*alloc/i) {
			$allocs{$address} = $location;

			# clear the double free count if it exists
			if (defined($doublefree{$address})) {
				$doublefree{$address} = 0;
			}
		}
		# remove for free
		if ($type =~ /\*free/i) {
			$allocs{$address} = "";
			if (!defined($doublefree{$address})) {
				$doublefree{$address} = 0;
			}
			$doublefree{$address}++;
		}
	}
}
close(IN);

# iterate through and identify allocs without a free
foreach $address (sort keys %allocs) {
	if ($allocs{$address} ne "") {
		printf "$address\t$allocs{$address}\n";
	}
}

# iterate through and identify double frees
foreach $address (sort keys %doublefree) {
	if ($doublefree{$address} > 1) {
		printf "$address\t$doublefree{$address}\n";
	}
}
