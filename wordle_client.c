#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h> 
#include <sys/types.h>      // data types used by sockets
#include <sys/socket.h>     // socket(), bind(), listen(), accept(), connect()
#include <netinet/in.h>     // sockaddr_in structure, htons(), htonl()
#include <arpa/inet.h>      // inet_addr(), inet_ntoa() for IP conversion
#include <netdb.h>          // gethostbyname(), optional for advanced DNS lookup



int main() {
	//Create socket
	int sockfd = socket(AF_INET, SOCK_STREAM, 0);
	if(sockfd == -1) {
		perror("ERROR: socket() failed");
		return EXIT_FAILURE;
	}

	//Define struct for connection
	struct sockaddr_in server_addr;
	server_addr.sin_family = AF_INET;
	server_addr.sin_port = htons(12345);
	server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");

	//Connect this process to the port
	printf("Client: Connecting to server...\n");
	if(connect(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr)) != 0) {
		perror("ERROR: connect() failed");
		return EXIT_FAILURE;
	}
	printf("Client: Connected to server.\n");

	
	char *guess = malloc(6);
	char *reply = malloc(9);
	

	//Loop until a * is received
	while(*reply != '*') {
		//Send message;
		printf("Guess: ");
		fflush(stdout);
		fgets(guess, 6, stdin);
		guess[strcspn(guess, "\n")] = '\0';

		int c;
		while((c = getchar() != '\n' && c != EOF));

		send(sockfd, guess, 5, 0);
		printf("Client: Message sent!\n");

		//Receive reply
		//recv(sockfd, reply, 9, 0);
		//printf("Server says: %s\n", reply);

		unsigned char buf[8];
		ssize_t r = recv(sockfd, buf, 8, MSG_WAITALL);

		if (r != 8) {
		    perror("ERROR: recv() failed");
		    break;
		}
		
		char validity = buf[0];
		short lives_net;

		memcpy(&lives_net, buf + 1, 2);
		short lives = ntohs(lives_net);

		char mask[6];
		memcpy(mask, buf + 3, 5);
		mask[5] = '\0';

		printf("Server says: %s (valid=%c, lives=%d)\n", mask, validity, lives);
	}

}