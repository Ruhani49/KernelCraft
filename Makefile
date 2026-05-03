build:
	gcc process_generator.c headers.c -o process_generator.out
	gcc clk.c -o clk.out
	gcc scheduler.c HPF.c RR.c TwoCPU.c queue.c headers.c hash_table.c MMU.c -o scheduler.out -lm
	gcc process.c headers.c -o process.out
	gcc processRR.c headers.c -o processRR.out
	gcc test_generator.c -o test_generator.out

clean:
	rm -f *.out  processes.txt

all: clean build

run:
	./process_generator.out
