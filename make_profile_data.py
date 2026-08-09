def main():
	with open("synthetic.csv", "w") as f:
		for i in range(0, 200000, 2):
			f.write(f"NEW,{i+1},BID,LIMIT,100.00,10\n")
			f.write(f"NEW,{i+2},ASK,LIMIT,100.00,10\n")

if __name__ == "__main__":
	main()
