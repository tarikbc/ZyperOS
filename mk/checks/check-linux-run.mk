CHECKS += check-linux-run
#| a command given to `tools/linux-run.py` runs in the container word for word and its exit status
#| comes back, with a stand-in for Docker: a script that ends with a failed command's status is red,
#| a variable of its own has its value, and quotes, back-ticks, dollar signs, spaces and an empty
#| word arrive as they were given (`tools/linux-run-check.py`)

check-linux-run:
	@python3 tools/linux-run-check.py
