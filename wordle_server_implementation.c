#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <pthread.h>
#include <fcntl.h>
#include <unistd.h> 
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <signal.h>
#include <ctype.h>

volatile sig_atomic_t shutdown_flag = 0;
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
int sockfd; //Server socket

extern int total_guesses;
extern int total_wins;
extern int total_losses;
extern char ** words;

void *client_thread(void *arg);

char *create_reply(char *guess, char *correct);

void setSignals();

//Sorting words array
int compare_words(const void *a, const void *b) {
    const char *word1 = *(const char **)a;
    const char *word2 = *(const char **)b;
    return strcmp(word1, word2);
}

struct thread_data {
	int client_fd;
	int num_words;
	char **dict;
};

int wordle_server( int argc, char ** argv ) {
	//Ensure argument usage
	if(argc != 5) {
		perror("ERROR: Invalid argument(s)\nUsage: ./hw3.out <listener-port> <seed> <dictionary-filename> <num-words>\n");
		return EXIT_FAILURE;
	}

	setvbuf( stdout, NULL, _IONBF, 0 );

	setSignals();

	if (!words) {
	    words = calloc(1, sizeof(char *));
	}

	/* Testing create_reply function
	char *g = "muddy";
	char *c = "udder";
	char *reply = create_reply(g, c);
	printf("%s\n", reply);
	*/

	//Defining command line arguments
	int port = atoi(*(argv + 1));
	int seed = atoi(*(argv + 2));
	FILE *file = fopen(*(argv + 3), "r");
	if(!file) {
		perror("ERROR: fopen() failed\n");
		return EXIT_FAILURE;
	}
	int num_words = atoi(*(argv + 4));

	//Set random seed
	srand(seed);

	//Parsing through the dictionairy
	char **dict_words = calloc((num_words + 1), sizeof(char *));
	char *line = malloc(10);
	for(int i = 0; i < num_words; i++) {
		fgets(line, 10, file);
		//Replace newline with null terminator
		//*(line + strlen(line) - 1) = '\0';
		*(line + strcspn(line, "\r\n")) = '\0';

		*(dict_words + i) = malloc(6);
		strcpy(*(dict_words + i), line);
	}
	fclose(file);
	free(line);

	printf("MAIN: opened %s (%d words)\n", *(argv + 3), num_words);
	printf("MAIN: seeded pseudo-random number generator with %d\n", seed);

	//-- Setup TCP Socket --
	//Create socket
	sockfd = socket(AF_INET, SOCK_STREAM, 0);
	if(sockfd == -1) {
		perror("ERROR: socket() failed");
		return EXIT_FAILURE;
	}

	//Define struct for binding
	struct sockaddr_in addr;
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	addr.sin_addr.s_addr = INADDR_ANY;

	//Bind this process to the port
	if(bind(sockfd, (struct sockaddr*)&addr, sizeof(addr)) != 0) {
		perror("ERROR: bind() failed");
		return EXIT_FAILURE;
	}

	//Listen for incoming connections
	if(listen(sockfd, 10) != 0) {
		perror("ERROR: listen() failed");
		return EXIT_FAILURE;
	}

	printf("MAIN: Wordle server listening on port {%d}\n", port);

	//Loop to accept connections
	while(!shutdown_flag) {
		//Used to hold client info
		struct sockaddr_in clientAddr;
		socklen_t clientAddrSize = sizeof(clientAddr);

		//Accept an incoming connection
		int client_fd = accept(sockfd, (struct sockaddr*)&clientAddr, &clientAddrSize);
		if(client_fd == -1) {
			if(shutdown_flag) break;
			perror("ERROR: accept() failed");
			continue;
		}

		printf("MAIN: rcvd incoming connection request\n");

		//Create new thread
		pthread_t tid;
		struct thread_data *td = malloc(sizeof(*td));
		td->client_fd = client_fd;
		td->num_words = num_words;
		td->dict = dict_words;
		pthread_create(&tid, NULL, client_thread, td);
		pthread_detach(tid);
	}

	//Free words memory
	for(int i = 0; i < num_words; i++) {
		free(*(dict_words + i));
	}
	free(dict_words);

	//Count words
    int count = 0;
    while (words[count] != NULL) count++;

    //Sort alphabetically
    qsort(words, count, sizeof(char *), compare_words);


	return EXIT_SUCCESS;
}




void *client_thread(void *arg) {
	//Get thread data
	struct thread_data *td = arg;
	int client_fd = td->client_fd;
	char **dict_words = td->dict;

	//Pick a random index to get a word from
	int wordIndex = rand() % (td->num_words);
	char *word = *(dict_words + wordIndex);

	//Define number of guesses (lives) and a buffer
	short lives = 6;
	char *guess = malloc(6);

	//printf("Word is \"%s\"\n", word);
	int gameRunning = 1;
	while(lives > 0 && gameRunning) {
		//Wait for the guess to come
		printf("THREAD %lu: waiting for guess\n", pthread_self());
		memset(guess, 0, 6);
		int bytes = recv(client_fd, guess, 5, 0);
		if(bytes > 0)
			*(guess + bytes) = '\0';
		if(bytes == -1) {
			perror("ERROR: recv() failed");
			return NULL;
		}
		//Client disconnect (loss)
		if(bytes == 0) {
			printf("THREAD %lu: client gave up; closing TCP connection...\n", pthread_self());
		    char *temp = malloc(6);
			for(int i = 0; i < 5; i++) *(temp + i) = toupper(*(word + i));
			*(temp + 5) = '\0';
		    printf("THREAD %lu: game over; word was %s!\n", pthread_self(), temp);
			free(temp);

		    pthread_mutex_lock(&lock);
		    total_losses++;
		    pthread_mutex_unlock(&lock);

		    char *final_msg = malloc(8);
		    *final_msg = 'N';
		    short lives_net = htons(lives);
		    memcpy(final_msg + 1, &lives_net, 2);
		    memcpy(final_msg + 3, "-----", 5);
		    send(client_fd, final_msg, 8, 0);
		    free(final_msg);

		    //Add to words array
			pthread_mutex_lock(&lock);
			int wordCount = 0;
			while (words && *(words + wordCount)) {
			    wordCount++;
			}
			words = realloc(words, (wordCount + 2) * sizeof(char *));
			char *upperWord = malloc(6);
			for(int i = 0; i < 5; i++) *(upperWord + i) = toupper(*(word + i));
			*(upperWord + 5) = '\0';

			//Find correct spot for alphabetical order
			int index = wordCount;
			while(index > 0 && strcmp(*(words + index - 1), upperWord) > 0) {
				*(words + index) = *(words + index - 1);
				index--;
			}

			*(words + index) = strdup(upperWord);
			*(words + wordCount + 1) = NULL;
			free(upperWord);
			pthread_mutex_unlock(&lock);

		    close(client_fd);
		    free(td);
		    free(guess);
		    pthread_exit(EXIT_SUCCESS);
		}

		printf("THREAD %lu: rcvd guess: %s\n", pthread_self(), guess);

		//Create the 5-byte reply based off of the guess
		char *reply;
		reply = create_reply(guess, word);
		//printf("MADE REPLY: %s\n", reply);

		//Variable to add to reply later
		char *validity = malloc(2);
		*(validity + 1) = '\0';

		//Ensure validity *NEEDS TESTING*
		int valid = 0;
		for(int i = 0; i < td->num_words; i++) {
			//If not equal
			if(strcmp(*(dict_words + i), guess) == 0) {
		        valid = 1;
		        break;
		    }
		}


		//Not a valid guess
		if(!valid) {
			//Reply N + guesses left + ?????
			*validity = 'N';
			printf("THREAD %lu: invalid guess; sending reply: ????? (%hd guess%s left)\n", pthread_self(), lives, lives == 1 ? "" : "es");
			strcpy(reply, "?????");
			
			//send(client_fd, reply, 9, 0);
			
		}
		//Valid guess
		else {
			//Add to total guesses
			pthread_mutex_lock(&lock);
			total_guesses++;
			pthread_mutex_unlock(&lock);

			lives--;
			printf("THREAD %lu: sending reply: %s (%hd guess%s left)\n", pthread_self(), reply, lives, lives == 1 ? "" : "es");
			*validity = 'Y';

			//See if guess is corrrect (All are uppercase)
			int correctWord = 1;
			for(int i = 0; i < 5; i++) {
				//If true - not correct
				if(toupper(*(reply + i)) != *(reply + i) || *(reply + i) == '-') {
					correctWord = 0;
					break;
				}
			}

			//Game ended or completed
			if(correctWord == 1 || lives == 0) {
				char *temp = malloc(6);
				for(int i = 0; i < 5; i++) *(temp + i) = toupper(*(word + i));
				*(temp + 5) = '\0';
				printf("THREAD %lu: game over; word was %s!\n", pthread_self(), temp);
				free(temp);

				//Add to total_wins/losses
				pthread_mutex_lock(&lock);
				if (correctWord)
				    total_wins++;
				else
				    total_losses++;
				pthread_mutex_unlock(&lock);

				char *final_reply = malloc(8);
				*(validity) = 'Y';

				short lives_net = htons(lives);

				memcpy(final_reply, validity, 1);
				memcpy(final_reply + 1, &lives_net, 2);
				memcpy(final_reply + 3, reply, 5);

				send(client_fd, final_reply, 8, 0);
				free(final_reply);

				gameRunning = 0;
				free(reply);
				free(validity);
				free(guess);

				//Add to words array
				pthread_mutex_lock(&lock);
				int wordCount = 0;
				while (words && *(words + wordCount)) {
				    wordCount++;
				}
				words = realloc(words, (wordCount + 2) * sizeof(char *));
				char *upperWord = malloc(6);
				for(int i = 0; i < 5; i++) *(upperWord + i) = toupper(*(word + i));
				*(upperWord + 5) = '\0';

				//Find correct spot for alphabetical order
				int index = wordCount;
				while(index > 0 && strcmp(*(words + index - 1), upperWord) > 0) {
					*(words + index) = *(words + index - 1);
					index--;
				}

				*(words + index) = strdup(upperWord);
				*(words + wordCount + 1) = NULL;
				free(upperWord);
				pthread_mutex_unlock(&lock);

				free(td);

				pthread_exit(EXIT_SUCCESS);
			}
		}

		//Create final reply to send to client
		char *final_reply = malloc(8);

		short lives_net = htons(lives);

		memcpy(final_reply, validity, 1);
		memcpy(final_reply + 1, &lives_net, 2);
		memcpy(final_reply + 3, reply, 5);

		//sprintf(final_reply, "%s%hd%s", validity, lives, reply);
		send(client_fd, final_reply, 8, 0);


		free(reply);
		free(validity);
		free(final_reply);

	}
	free(guess);

	//Add to words array
	pthread_mutex_lock(&lock);
	int wordCount = 0;
	while (words && *(words + wordCount)) {
	    wordCount++;
	}
	words = realloc(words, (wordCount + 2) * sizeof(char *));
	char *upperWord = malloc(6);
	for(int i = 0; i < 5; i++) *(upperWord + i) = toupper(*(word + i));
	*(upperWord + 5) = '\0';

	//Find correct spot for alphabetical order
	int index = wordCount;
	while(index > 0 && strcmp(*(words + index - 1), upperWord) > 0) {
		*(words + index) = *(words + index - 1);
		index--;
	}

	*(words + index) = strdup(upperWord);
	*(words + wordCount + 1) = NULL;
	free(upperWord);
	pthread_mutex_unlock(&lock);

	free(td);

	close(client_fd);

	pthread_exit(EXIT_SUCCESS);
}



//Create a reply for the client based off the guess
char *create_reply(char *guess, char *correct) {
	//String to hold the reply
	char *reply = malloc(6);
	strcpy(reply, "-----");

	//First look for exact matches
	for(int i = 0; i < 5; i++) {
		//Gets current letters for comparison
		char guess_letter = tolower(*(guess + i));
		char correct_letter = tolower(*(correct + i));

		//If the guess has an exact match 
		if(guess_letter == correct_letter) {
			if(*(reply + i) == '-')
				*(reply + i) = toupper(correct_letter);
		}
	}

	//Now look for appearances
	for(int i = 0; i < 5; i++) {
		//Gets current letters for comparison
		char guess_letter = tolower(*(guess + i));

		//Number of times letter appears in correct (if any)
		int count = 0;
		for(int j = 0; j < 5; j++) {
			//Appearance found
			if(*(correct + j) == guess_letter)
				count++;
		}

		//Loop through current reply to see if there already exists a lowercase letter
		for(int j = 0; j < 5; j++) {
			//Spot taken up, decrement count
			if(tolower(*(reply + j)) == guess_letter) {
				count--;
			}
		}

		//If count = 0 there are 0 appearances left to cover
		if(count == 0) 
			continue;

		//Set equal to lowercase (show there is an appearance somewhere else)
		if(*(reply + i) == '-')
			*(reply + i) = tolower(guess_letter);

		
	}

	return reply;


}


//Allows submitty to stop the process
void sigusr1_handler(int sig) {
	shutdown_flag = 1;
	printf("MAIN: SIGUSR1 rcvd; Wordle server shutting down...\n");
	close(sockfd);
}




//Ignores client input or termination signals
void setSignals() {
	signal(SIGINT, SIG_IGN);
	signal(SIGTERM, SIG_IGN);
	signal(SIGUSR2, SIG_IGN);
	signal(SIGUSR1, sigusr1_handler);
}
