import random

# Generate 1000 unique (source, target) tuples
unique_tuples = set()

while len(unique_tuples) < 1000:
    source = random.randint(1, 4000000)
    target = random.randint(1, 4000000)
    if (source, target) not in unique_tuples:
        unique_tuples.add((source, target))

# Save the tuples to a file
with open('tuples_4m.txt', 'w') as file:
    for source, target in unique_tuples:
        file.write(f"{source},{target}\n")